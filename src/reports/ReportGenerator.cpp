#include "reports/ReportGenerator.h"

#include <algorithm>
#include <map>

#include "services/ValidationService.h"
#include "util/DateUtil.h"
#include "util/Errors.h"
#include "util/Money.h"

namespace et {

namespace {
const char* kSignedEffect = "CASE WHEN t.transaction_type IN ('INCOME','TRANSFER_IN') THEN t.amount ELSE -t.amount END";
void addUnique(std::vector<std::string>& v, const std::string& s) {
    if (std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s);
}
}  // namespace

Report ReportGenerator::aggregate(const std::string& title, const std::string& sql, const std::vector<Param>& params,
                                  const std::string& cur) {
    Report r;
    r.title = title;
    r.currency = cur;
    std::map<std::string, size_t> index;
    auto st = db_.prepare(sql, params);
    while (st.step()) {
        const std::string label = st.getText(0), from = st.getText(1);
        const auto conv = currency_.convert(st.getInt(2), from, cur);
        if (!conv) {
            addUnique(r.warnings, "No exchange rate stored for " + from + " -> " + cur + "; those amounts are excluded.");
            continue;
        }
        auto it = index.find(label);
        if (it == index.end()) {
            index[label] = r.rows.size();
            r.rows.push_back({label, *conv, 0});
        } else {
            r.rows[it->second].amount += *conv;
        }
        r.total += *conv;
    }
    if (r.total > 0)
        for (auto& row : r.rows) row.share = row.amount * 1000 / r.total;
    return r;
}

static std::string typeName(TransactionType t) { return t == TransactionType::Income ? "Income" : "Expense"; }

static void requireIncomeOrExpense(TransactionType t) {
    if (t != TransactionType::Income && t != TransactionType::Expense) throw ValidationError("Report type must be income or expense");
}

Report ReportGenerator::periodTotals(int64_t userId, TransactionType type, Granularity g, const std::string& from,
                                     const std::string& to, const std::string& cur) {
    requireIncomeOrExpense(type);
    ValidationService::dateRange(from, to);
    const char* fmt = "%Y-%m-%d";
    const char* name = "Daily";
    switch (g) {
        case Granularity::Weekly: fmt = "%Y-W%W"; name = "Weekly"; break;
        case Granularity::Monthly: fmt = "%Y-%m"; name = "Monthly"; break;
        case Granularity::Yearly: fmt = "%Y"; name = "Yearly"; break;
        default: break;
    }
    return aggregate(std::string(name) + " " + typeName(type) + " (" + from + " to " + to + ")",
                     "SELECT strftime(?, t.transaction_date) AS k, t.currency, SUM(t.amount) FROM transactions t "
                     "WHERE t.user_id=? AND t.transaction_type=? AND t.transaction_date BETWEEN ? AND ? "
                     "GROUP BY k, t.currency ORDER BY k",
                     {fmt, userId, toDb(type), from, to}, cur);
}

Report ReportGenerator::byAccount(int64_t userId, TransactionType type, const std::string& from, const std::string& to, const std::string& cur) {
    requireIncomeOrExpense(type);
    ValidationService::dateRange(from, to);
    return aggregate(typeName(type) + " by account (" + from + " to " + to + ")",
                     "SELECT a.account_name, t.currency, SUM(t.amount) FROM transactions t JOIN accounts a ON a.account_id=t.account_id "
                     "WHERE t.user_id=? AND t.transaction_type=? AND t.transaction_date BETWEEN ? AND ? "
                     "GROUP BY a.account_id, t.currency ORDER BY a.account_name",
                     {userId, toDb(type), from, to}, cur);
}

Report ReportGenerator::byCategory(int64_t userId, TransactionType type, const std::string& from, const std::string& to, const std::string& cur) {
    requireIncomeOrExpense(type);
    ValidationService::dateRange(from, to);
    Report r = aggregate(typeName(type) + " by category (" + from + " to " + to + ")",
                         "SELECT c.category_name, t.currency, SUM(t.amount) FROM transactions t JOIN categories c ON c.category_id=t.category_id "
                         "WHERE t.user_id=? AND t.transaction_type=? AND t.transaction_date BETWEEN ? AND ? "
                         "GROUP BY c.category_id, t.currency",
                         {userId, toDb(type), from, to}, cur);
    std::sort(r.rows.begin(), r.rows.end(), [](const ReportRow& a, const ReportRow& b) { return a.amount > b.amount; });
    return r;
}

Report ReportGenerator::categorySpendingAnalysis(int64_t userId, const std::string& from, const std::string& to, const std::string& cur) {
    Report r = byCategory(userId, TransactionType::Expense, from, to, cur);
    r.title = "Category spending analysis (" + from + " to " + to + ")";
    return r;
}

std::vector<AccountPeriodRow> ReportGenerator::accountIncomeExpense(int64_t userId, const std::string& from, const std::string& to) {
    ValidationService::dateRange(from, to);
    std::vector<AccountPeriodRow> out;
    auto st = db_.prepare(
        "SELECT a.account_name, a.currency, "
        "COALESCE(SUM(CASE WHEN t.transaction_type='INCOME' THEN t.amount END),0), "
        "COALESCE(SUM(CASE WHEN t.transaction_type='EXPENSE' THEN t.amount END),0), "
        "COALESCE(SUM(CASE WHEN t.transaction_type='TRANSFER_IN' THEN t.amount END),0), "
        "COALESCE(SUM(CASE WHEN t.transaction_type='TRANSFER_OUT' THEN t.amount END),0) "
        "FROM accounts a LEFT JOIN transactions t ON t.account_id=a.account_id AND t.transaction_date BETWEEN ? AND ? "
        "WHERE a.user_id=? GROUP BY a.account_id ORDER BY a.account_name",
        {from, to, userId});
    while (st.step()) out.push_back({st.getText(0), st.getText(1), st.getInt(2), st.getInt(3), st.getInt(4), st.getInt(5)});
    return out;
}

AccountStatement ReportGenerator::accountStatement(int64_t userId, int64_t accountId, const std::string& from, const std::string& to) {
    ValidationService::dateRange(from, to);
    AccountStatement s;
    s.account = accounts_.get(userId, accountId);
    s.from = from;
    s.to = to;
    {
        auto st = db_.prepare(std::string("SELECT COALESCE(SUM(") + kSignedEffect + "),0) FROM transactions t WHERE t.account_id=? AND t.user_id=? AND t.transaction_date<?",
                              {accountId, userId, from});
        st.step();
        s.openingBalance = s.account.openingBalance + st.getInt(0);
    }
    int64_t running = s.openingBalance;
    auto st = db_.prepare(
        std::string("SELECT t.transaction_date,t.transaction_type,t.description,COALESCE(c.category_name,''),") + kSignedEffect +
            ",t.transaction_id FROM transactions t LEFT JOIN categories c ON c.category_id=t.category_id "
            "WHERE t.account_id=? AND t.user_id=? AND t.transaction_date BETWEEN ? AND ? ORDER BY t.transaction_date, t.transaction_id",
        {accountId, userId, from, to});
    while (st.step()) {
        StatementLine l;
        l.date = st.getText(0);
        l.type = st.getText(1);
        l.description = st.getText(2);
        l.category = st.getText(3);
        l.amount = st.getInt(4);
        l.transactionId = st.getInt(5);
        running += l.amount;
        l.balance = running;
        if (l.amount >= 0) s.totalIn += l.amount; else s.totalOut += -l.amount;
        s.lines.push_back(std::move(l));
    }
    s.closingBalance = running;
    return s;
}

Report ReportGenerator::accountBalanceHistory(int64_t userId, int64_t accountId, const std::string& from, const std::string& to) {
    const AccountStatement s = accountStatement(userId, accountId, from, to);
    Report r;
    r.title = "Balance history: " + s.account.name + " (" + from + " to " + to + ")";
    r.currency = s.account.currency;
    for (const auto& l : s.lines) {
        if (!r.rows.empty() && r.rows.back().label == l.date) r.rows.back().amount = l.balance;
        else r.rows.push_back({l.date, l.balance, 0});
    }
    r.total = s.closingBalance;
    return r;
}

IncomeVsExpense ReportGenerator::incomeVsExpense(int64_t userId, const std::string& from, const std::string& to, const std::string& cur) {
    ValidationService::dateRange(from, to);
    IncomeVsExpense r;
    r.currency = cur;
    auto st = db_.prepare(
        "SELECT transaction_type, currency, SUM(amount) FROM transactions WHERE user_id=? AND transaction_type IN ('INCOME','EXPENSE') "
        "AND transaction_date BETWEEN ? AND ? GROUP BY transaction_type, currency",
        {userId, from, to});
    while (st.step()) {
        const auto conv = currency_.convert(st.getInt(2), st.getText(1), cur);
        if (!conv) {
            addUnique(r.warnings, "No exchange rate stored for " + st.getText(1) + " -> " + cur + "; those amounts are excluded.");
            continue;
        }
        if (st.getText(0) == "INCOME") r.income += *conv; else r.expense += *conv;
    }
    r.savings = r.income - r.expense;
    return r;
}

Report ReportGenerator::monthlySavings(int64_t userId, int year, const std::string& cur) {
    ValidationService::monthYear(1, year);
    Report r;
    r.title = "Monthly savings " + std::to_string(year);
    r.currency = cur;
    for (int m = 1; m <= 12; ++m) {
        const IncomeVsExpense x = incomeVsExpense(userId, date::monthStart(year, m), date::monthEnd(year, m), cur);
        char label[16];
        std::snprintf(label, sizeof label, "%04d-%02d", year, m);
        r.rows.push_back({label, x.savings, 0});
        r.total += x.savings;
        for (const auto& w : x.warnings) addUnique(r.warnings, w);
    }
    return r;
}

AnnualSummary ReportGenerator::annualSummary(int64_t userId, int year, const std::string& cur) {
    AnnualSummary a;
    a.year = year;
    a.totals = incomeVsExpense(userId, date::yearStart(year), date::yearEnd(year), cur);
    a.monthlySavings = monthlySavings(userId, year, cur).rows;
    a.topExpenseCategories = byCategory(userId, TransactionType::Expense, date::yearStart(year), date::yearEnd(year), cur);
    a.incomeByCategory = byCategory(userId, TransactionType::Income, date::yearStart(year), date::yearEnd(year), cur);
    return a;
}

Consolidated ReportGenerator::totalFinancialPosition(int64_t userId, const std::string& cur) { return accounts_.consolidated(userId, cur); }

std::vector<BudgetStatus> ReportGenerator::budgetUtilization(int64_t userId, int month, int year) { return budgets_.list(userId, month, year); }

Dashboard ReportGenerator::dashboard(int64_t userId, const std::string& cur) {
    Dashboard d;
    d.reportingCurrency = cur;
    d.position = accounts_.consolidated(userId, cur);
    d.accounts = accounts_.list(userId, true);
    d.activeAccounts = static_cast<int>(std::count_if(d.accounts.begin(), d.accounts.end(), [](const Account& a) { return a.isActive; }));
    for (const auto& w : d.position.unconverted) d.warnings.push_back("Balance of " + w + " not included in totals (no exchange rate).");

    const int y = date::currentYear(), m = date::currentMonth();
    const IncomeVsExpense all = incomeVsExpense(userId, "1900-01-01", "2200-12-31", cur);
    d.totalIncome = all.income;
    d.totalExpenses = all.expense;
    for (const auto& w : all.warnings) addUnique(d.warnings, w);
    const IncomeVsExpense month = incomeVsExpense(userId, date::monthStart(y, m), date::monthEnd(y, m), cur);
    d.monthIncome = month.income;
    d.monthExpenses = month.expense;
    d.monthSavings = month.savings;

    const Report top = byCategory(userId, TransactionType::Expense, date::monthStart(y, m), date::monthEnd(y, m), cur);
    if (!top.rows.empty()) {
        d.topCategory = top.rows.front().label;
        d.topCategoryAmount = top.rows.front().amount;
    }
    TransactionFilter f;
    f.limit = 5;
    d.recent = transactions_.search(userId, f);
    d.budgets = budgets_.list(userId, m, y);
    return d;
}

}  // namespace et
