#include "managers/TransactionManager.h"

#include "services/ValidationService.h"
#include "util/Errors.h"
#include "util/Money.h"

namespace et {

namespace {
const char* kSelect =
    "SELECT t.transaction_id,t.user_id,t.account_id,t.category_id,t.transfer_id,t.transaction_type,t.amount,t.currency,"
    "t.description,t.transaction_date,t.payment_method,t.created_at,t.updated_at,a.account_name,COALESCE(c.category_name,'') "
    "FROM transactions t JOIN accounts a ON a.account_id=t.account_id "
    "LEFT JOIN categories c ON c.category_id=t.category_id ";

TransactionView read(Statement& st) {
    TransactionView v;
    Transaction& t = v.tx;
    t.id = st.getInt(0);
    t.userId = st.getInt(1);
    t.accountId = st.getInt(2);
    t.categoryId = st.getOptInt(3);
    t.transferId = st.getOptInt(4);
    t.type = transactionTypeFromDb(st.getText(5));
    t.amount = st.getInt(6);
    t.currency = st.getText(7);
    t.description = st.getText(8);
    t.date = st.getText(9);
    t.paymentMethod = st.getText(10);
    t.createdAt = st.getText(11);
    t.updatedAt = st.getText(12);
    v.accountName = st.getText(13);
    v.categoryName = st.getText(14);
    return v;
}
}  // namespace

std::vector<std::string> TransactionManager::paymentMethods() {
    std::vector<std::string> out;
    auto st = db_.prepare("SELECT name FROM payment_methods ORDER BY rowid");
    while (st.step()) out.push_back(st.getText(0));
    return out;
}

void TransactionManager::validateInput(int64_t userId, const TransactionInput& in, const Account& acct) {
    if (in.type != TransactionType::Income && in.type != TransactionType::Expense)
        throw ValidationError("Only income and expense can be entered here; use Transfer for moving money");
    if (!acct.isActive) throw BusinessRuleError("Account '" + acct.name + "' is inactive and cannot accept transactions");
    ValidationService::positiveAmount(in.amount);
    ValidationService::date("Transaction date", in.date);
    ValidationService::optionalText("Description", in.description, 200);
    const Category c = categories_.get(userId, in.categoryId);
    const CategoryType want = in.type == TransactionType::Income ? CategoryType::Income : CategoryType::Expense;
    if (c.type != want) throw ValidationError("Category '" + c.name + "' is not an " + (want == CategoryType::Income ? "income" : "expense") + " category");
    auto st = db_.prepare("SELECT name FROM payment_methods WHERE name=?", {in.paymentMethod});
    if (!st.step()) throw ValidationError("Unknown payment method '" + in.paymentMethod + "'");
}

int64_t TransactionManager::add(int64_t userId, const TransactionInput& in) {
    auto tx = db_.beginTransaction();
    Account acct;
    if (in.accountId) {
        acct = accounts_.get(userId, *in.accountId);
    } else {
        auto d = accounts_.defaultAccount(userId);
        if (!d) throw BusinessRuleError("You have no default account. Create or select an account first.");
        acct = *d;
    }
    validateInput(userId, in, acct);
    db_.execute(
        "INSERT INTO transactions(user_id,account_id,category_id,transaction_type,amount,currency,description,transaction_date,payment_method) "
        "VALUES(?,?,?,?,?,?,?,?,?)",
        {userId, acct.id, in.categoryId, toDb(in.type), in.amount, acct.currency,
         ValidationService::optionalText("Description", in.description, 200), in.date, in.paymentMethod});
    const int64_t id = db_.lastInsertId();
    accounts_.assertFundsInvariant(userId, acct.id);
    tx.commit();
    return id;
}

void TransactionManager::edit(int64_t userId, int64_t transactionId, const TransactionInput& in) {
    auto tx = db_.beginTransaction();
    const TransactionView old = get(userId, transactionId);
    if (isTransferLeg(old.tx.type)) throw BusinessRuleError("Transfers cannot be edited here. Delete the transfer and re-create it.");
    if (in.type != old.tx.type) throw ValidationError("The type (income/expense) of an existing transaction cannot be changed");
    const Account oldAcct = accounts_.get(userId, old.tx.accountId);
    if (!oldAcct.isActive) throw BusinessRuleError("Account '" + oldAcct.name + "' is inactive; reactivate it to change its transactions");
    const Account newAcct = accounts_.get(userId, in.accountId.value_or(old.tx.accountId));
    if (newAcct.currency != oldAcct.currency)
        throw BusinessRuleError("Moving a transaction to an account with a different currency is not allowed");
    validateInput(userId, in, newAcct);
    // Reversal of the old effect and application of the new one happen implicitly: the ledger row is updated and
    // balances are always derived from the ledger, then verified for every affected account.
    db_.execute(
        "UPDATE transactions SET account_id=?, category_id=?, amount=?, description=?, transaction_date=?, payment_method=?, "
        "updated_at=datetime('now') WHERE transaction_id=? AND user_id=?",
        {newAcct.id, in.categoryId, in.amount, ValidationService::optionalText("Description", in.description, 200), in.date,
         in.paymentMethod, transactionId, userId});
    accounts_.assertFundsInvariant(userId, oldAcct.id);
    if (newAcct.id != oldAcct.id) accounts_.assertFundsInvariant(userId, newAcct.id);
    tx.commit();
}

void TransactionManager::remove(int64_t userId, int64_t transactionId) {
    auto tx = db_.beginTransaction();
    const TransactionView old = get(userId, transactionId);
    if (isTransferLeg(old.tx.type)) throw BusinessRuleError("Transfers cannot be deleted here. Reverse the transfer instead.");
    const Account acct = accounts_.get(userId, old.tx.accountId);
    if (!acct.isActive) throw BusinessRuleError("Account '" + acct.name + "' is inactive; reactivate it to change its transactions");
    db_.execute("DELETE FROM transactions WHERE transaction_id=? AND user_id=?", {transactionId, userId});
    accounts_.assertFundsInvariant(userId, acct.id);
    tx.commit();
}

TransactionView TransactionManager::get(int64_t userId, int64_t transactionId) {
    auto st = db_.prepare(std::string(kSelect) + "WHERE t.transaction_id=? AND t.user_id=?", {transactionId, userId});
    if (!st.step()) throw NotFoundError("Transaction " + std::to_string(transactionId) + " not found");
    return read(st);
}

std::vector<TransactionView> TransactionManager::search(int64_t userId, const TransactionFilter& f) {
    std::string sql = std::string(kSelect) + "WHERE t.user_id=?";
    std::vector<Param> p{userId};
    if (!f.types.empty()) {
        sql += " AND t.transaction_type IN (";
        for (size_t i = 0; i < f.types.size(); ++i) {
            sql += i ? ",?" : "?";
            p.emplace_back(toDb(f.types[i]));
        }
        sql += ")";
    }
    if (f.accountId) { sql += " AND t.account_id=?"; p.emplace_back(*f.accountId); }
    if (f.categoryId) { sql += " AND t.category_id=?"; p.emplace_back(*f.categoryId); }
    if (f.dateFrom) { sql += " AND t.transaction_date>=?"; p.emplace_back(*f.dateFrom); }
    if (f.dateTo) { sql += " AND t.transaction_date<=?"; p.emplace_back(*f.dateTo); }
    if (f.minAmount) { sql += " AND t.amount>=?"; p.emplace_back(*f.minAmount); }
    if (f.maxAmount) { sql += " AND t.amount<=?"; p.emplace_back(*f.maxAmount); }
    if (f.paymentMethod) { sql += " AND t.payment_method=?"; p.emplace_back(*f.paymentMethod); }
    if (f.keyword && !ValidationService::trim(*f.keyword).empty()) {
        const std::string kw = ValidationService::trim(*f.keyword);
        const std::string like = DatabaseManager::escapeLike(kw);
        sql += " AND (t.description LIKE ? ESCAPE '\\' OR a.account_name LIKE ? ESCAPE '\\' OR c.category_name LIKE ? ESCAPE '\\' "
               "OR t.transaction_date LIKE ? ESCAPE '\\'";
        for (int i = 0; i < 4; ++i) p.emplace_back(like);
        if (auto amt = money::parse(kw)) { sql += " OR t.amount=?"; p.emplace_back(*amt); }
        sql += ")";
    }
    switch (f.sort) {
        case SortOrder::LatestFirst: sql += " ORDER BY t.transaction_date DESC, t.transaction_id DESC"; break;
        case SortOrder::OldestFirst: sql += " ORDER BY t.transaction_date ASC, t.transaction_id ASC"; break;
        case SortOrder::HighestAmount: sql += " ORDER BY t.amount DESC, t.transaction_id DESC"; break;
        case SortOrder::LowestAmount: sql += " ORDER BY t.amount ASC, t.transaction_id DESC"; break;
    }
    if (f.limit > 0) sql += " LIMIT " + std::to_string(f.limit);
    std::vector<TransactionView> out;
    auto st = db_.prepare(sql, p);
    while (st.step()) out.push_back(read(st));
    return out;
}

}  // namespace et
