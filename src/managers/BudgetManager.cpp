#include "managers/BudgetManager.h"

#include "services/ValidationService.h"
#include "util/DateUtil.h"
#include "util/Errors.h"
#include "util/Money.h"

namespace et {

namespace {
const char* kSelect = "SELECT budget_id,user_id,account_id,category_id,budget_amount,currency,month,year FROM budgets ";
Budget read(Statement& st) {
    Budget b;
    b.id = st.getInt(0);
    b.userId = st.getInt(1);
    b.accountId = st.getOptInt(2);
    b.categoryId = st.getOptInt(3);
    b.amount = st.getInt(4);
    b.currency = st.getText(5);
    b.month = static_cast<int>(st.getInt(6));
    b.year = static_cast<int>(st.getInt(7));
    return b;
}
}  // namespace

BudgetLevel BudgetManager::levelFor(int64_t spent, int64_t budget) {
    if (spent > budget) return BudgetLevel::Exceeded;
    if (spent == budget) return BudgetLevel::Reached;
    if (spent * 100 >= budget * 80) return BudgetLevel::Warning;
    if (spent * 100 >= budget * 50) return BudgetLevel::Halfway;
    return BudgetLevel::Normal;
}

BudgetSetResult BudgetManager::set(int64_t userId, const BudgetInput& in) {
    ValidationService::positiveAmount(in.amount);
    ValidationService::monthYear(in.month, in.year);
    auto tx = db_.beginTransaction();
    std::string currency = in.currency;
    if (in.accountId) currency = accounts_.get(userId, *in.accountId).currency;  // account budgets use the account's currency
    ValidationService::currencyCode(currency);
    if (!currency_.isKnown(currency)) throw ValidationError("Unknown currency " + currency);
    if (in.categoryId) {
        if (categories_.get(userId, *in.categoryId).type != CategoryType::Expense)
            throw ValidationError("Budgets can only be set on expense categories");
    }

    BudgetSetResult res;
    Param acct(in.accountId), cat(in.categoryId);
    auto st = db_.prepare("SELECT budget_id FROM budgets WHERE user_id=? AND account_id IS ? AND category_id IS ? AND month=? AND year=? AND currency=?",
                          {userId, acct, cat, in.month, in.year, currency});
    if (st.step()) {
        res.budgetId = st.getInt(0);
        db_.execute("UPDATE budgets SET budget_amount=? WHERE budget_id=? AND user_id=?", {in.amount, res.budgetId, userId});
    } else {
        db_.execute("INSERT INTO budgets(user_id,account_id,category_id,budget_amount,currency,month,year) VALUES(?,?,?,?,?,?,?)",
                    {userId, acct, cat, in.amount, currency, in.month, in.year});
        res.budgetId = db_.lastInsertId();
        res.created = true;
    }

    // Overlap check: category budgets are independent limits, but their sum should not exceed the overall budget.
    if (in.categoryId && !in.accountId) {
        auto sum = db_.prepare("SELECT COALESCE(SUM(budget_amount),0) FROM budgets WHERE user_id=? AND account_id IS NULL AND category_id IS NOT NULL AND month=? AND year=? AND currency=?",
                               {userId, in.month, in.year, currency});
        sum.step();
        auto overall = db_.prepare("SELECT budget_amount FROM budgets WHERE user_id=? AND account_id IS NULL AND category_id IS NULL AND month=? AND year=? AND currency=?",
                                   {userId, in.month, in.year, currency});
        if (overall.step() && sum.getInt(0) > overall.getInt(0))
            res.warnings.push_back("Category budgets total " + money::format(sum.getInt(0), currency) + ", which exceeds the overall budget of " +
                                   money::format(overall.getInt(0), currency) + ". They overlap; spending is counted once in each budget, never summed.");
    }
    tx.commit();
    return res;
}

void BudgetManager::updateAmount(int64_t userId, int64_t budgetId, int64_t amount) {
    ValidationService::positiveAmount(amount);
    status(userId, budgetId);  // ownership check
    db_.execute("UPDATE budgets SET budget_amount=? WHERE budget_id=? AND user_id=?", {amount, budgetId, userId});
}

void BudgetManager::remove(int64_t userId, int64_t budgetId) {
    status(userId, budgetId);
    db_.execute("DELETE FROM budgets WHERE budget_id=? AND user_id=?", {budgetId, userId});
}

BudgetStatus BudgetManager::compute(const Budget& b) {
    BudgetStatus s;
    s.budget = b;
    if (b.accountId) s.accountName = accounts_.get(b.userId, *b.accountId).name;
    if (b.categoryId) s.categoryName = categories_.get(b.userId, *b.categoryId).name;

    // Only EXPENSE rows count: transfers are never expenses. Each budget is computed from raw ledger rows,
    // so overlapping overall/category budgets never double-count anything.
    std::string sql = "SELECT currency, COALESCE(SUM(amount),0) FROM transactions WHERE user_id=? AND transaction_type='EXPENSE' "
                      "AND transaction_date>=? AND transaction_date<?";
    std::vector<Param> p{b.userId, date::monthStart(b.year, b.month), date::nextMonthStart(b.year, b.month)};
    if (b.accountId) { sql += " AND account_id=?"; p.emplace_back(*b.accountId); }
    if (b.categoryId) { sql += " AND category_id=?"; p.emplace_back(*b.categoryId); }
    auto st = db_.prepare(sql + " GROUP BY currency", p);
    while (st.step()) {
        if (const auto c = currency_.convert(st.getInt(1), st.getText(0), b.currency)) s.spent += *c;
        else s.ratesMissing = true;
    }
    s.remaining = b.amount - s.spent;
    s.percent = static_cast<int>(s.spent * 100 / b.amount);
    s.level = levelFor(s.spent, b.amount);
    return s;
}

BudgetStatus BudgetManager::status(int64_t userId, int64_t budgetId) {
    auto st = db_.prepare(std::string(kSelect) + "WHERE budget_id=? AND user_id=?", {budgetId, userId});
    if (!st.step()) throw NotFoundError("Budget " + std::to_string(budgetId) + " not found");
    return compute(read(st));
}

std::vector<BudgetStatus> BudgetManager::list(int64_t userId, int month, int year) {
    std::vector<Budget> bs;
    {
        auto st = db_.prepare(std::string(kSelect) + "WHERE user_id=? AND month=? AND year=? ORDER BY category_id IS NOT NULL, budget_id", {userId, month, year});
        while (st.step()) bs.push_back(read(st));
    }
    std::vector<BudgetStatus> out;
    for (const Budget& b : bs) out.push_back(compute(b));
    return out;
}

std::vector<BudgetStatus> BudgetManager::alertsFor(int64_t userId, int64_t accountId, int64_t categoryId, const std::string& dateStr) {
    std::vector<BudgetStatus> out;
    if (!date::isValid(dateStr)) return out;
    const int year = std::stoi(dateStr.substr(0, 4)), month = std::stoi(dateStr.substr(5, 2));
    for (auto& s : list(userId, month, year)) {
        const bool catOk = !s.budget.categoryId || *s.budget.categoryId == categoryId;
        const bool accOk = !s.budget.accountId || *s.budget.accountId == accountId;
        if (catOk && accOk && s.level >= BudgetLevel::Warning) out.push_back(std::move(s));
    }
    return out;
}

}  // namespace et
