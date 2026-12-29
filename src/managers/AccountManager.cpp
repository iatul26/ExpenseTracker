#include "managers/AccountManager.h"

#include "services/ValidationService.h"
#include "util/Errors.h"
#include "util/Money.h"

namespace et {

namespace {
// Balance = opening balance + ledger. The ledger is the single source of truth.
const char* kSelect =
    "SELECT a.account_id,a.user_id,a.account_name,a.account_type,a.opening_balance,a.currency,a.description,"
    "a.credit_limit,a.created_at,a.is_active,a.is_default,"
    "a.opening_balance + COALESCE((SELECT SUM(CASE WHEN t.transaction_type IN ('INCOME','TRANSFER_IN') "
    "THEN t.amount ELSE -t.amount END) FROM transactions t WHERE t.account_id=a.account_id),0) AS balance "
    "FROM accounts a ";

Account read(Statement& st) {
    Account a;
    a.id = st.getInt(0);
    a.userId = st.getInt(1);
    a.name = st.getText(2);
    a.type = accountTypeFromDb(st.getText(3)).value_or(AccountType::Other);
    a.openingBalance = st.getInt(4);
    a.currency = st.getText(5);
    a.description = st.getText(6);
    a.creditLimit = st.getInt(7);
    a.createdAt = st.getText(8);
    a.isActive = st.getInt(9) != 0;
    a.isDefault = st.getInt(10) != 0;
    a.balance = st.getInt(11);
    return a;
}

void validateLimit(AccountType type, int64_t limit) {
    if (limit < 0 || limit > money::kMaxMinor) throw ValidationError("Credit limit is out of range");
    if (type == AccountType::CreditCard && limit == 0) throw ValidationError("A credit card needs a credit limit greater than zero");
}
}  // namespace

int64_t AccountManager::create(int64_t userId, const NewAccount& in) {
    const std::string name = ValidationService::requireText("Account name", in.name, 60);
    const std::string desc = ValidationService::optionalText("Description", in.description, 200);
    ValidationService::currencyCode(in.currency);
    if (!currency_.isKnown(in.currency))
        throw ValidationError("Currency " + in.currency + " is not supported yet. Add an exchange rate for it first.");
    validateLimit(in.type, in.creditLimit);
    if (in.openingBalance > money::kMaxMinor || in.openingBalance < -money::kMaxMinor)
        throw ValidationError("Opening balance is out of range");
    if (in.openingBalance < -in.creditLimit)
        throw ValidationError("A negative opening balance cannot exceed the credit limit");

    auto tx = db_.beginTransaction();
    bool first;
    {
        auto st = db_.prepare("SELECT COUNT(*) FROM accounts WHERE user_id=? AND is_active=1", {userId});
        st.step();
        first = st.getInt(0) == 0;
    }
    try {
        db_.execute(
            "INSERT INTO accounts(user_id,account_name,account_type,opening_balance,currency,description,credit_limit) "
            "VALUES(?,?,?,?,?,?,?)",
            {userId, name, toDb(in.type), in.openingBalance, in.currency, desc, in.creditLimit});
    } catch (const DatabaseError& e) {
        if (e.isConstraintViolation()) throw ValidationError("You already have an account named '" + name + "'");
        throw;
    }
    const int64_t id = db_.lastInsertId();
    if (first) db_.execute("UPDATE accounts SET is_default=1 WHERE account_id=? AND user_id=?", {id, userId});
    tx.commit();
    return id;
}

Account AccountManager::get(int64_t userId, int64_t accountId) {
    auto st = db_.prepare(std::string(kSelect) + "WHERE a.account_id=? AND a.user_id=?", {accountId, userId});
    if (!st.step()) throw NotFoundError("Account " + std::to_string(accountId) + " not found");
    return read(st);
}

std::vector<Account> AccountManager::list(int64_t userId, bool includeInactive) {
    std::vector<Account> out;
    auto st = db_.prepare(std::string(kSelect) + "WHERE a.user_id=?" + (includeInactive ? "" : " AND a.is_active=1") +
                              " ORDER BY a.is_default DESC, a.account_name",
                          {userId});
    while (st.step()) out.push_back(read(st));
    return out;
}

std::vector<Account> AccountManager::search(int64_t userId, const std::string& term) {
    std::vector<Account> out;
    const std::string like = DatabaseManager::escapeLike(term);
    auto st = db_.prepare(std::string(kSelect) +
                              "WHERE a.user_id=? AND (a.account_name LIKE ? ESCAPE '\\' OR a.description LIKE ? ESCAPE '\\' "
                              "OR a.account_type LIKE ? ESCAPE '\\' OR a.currency LIKE ? ESCAPE '\\') ORDER BY a.account_name",
                          {userId, like, like, like, like});
    while (st.step()) out.push_back(read(st));
    return out;
}

std::optional<Account> AccountManager::defaultAccount(int64_t userId) {
    auto st = db_.prepare(std::string(kSelect) + "WHERE a.user_id=? AND a.is_default=1", {userId});
    if (st.step()) return read(st);
    return std::nullopt;
}

void AccountManager::update(int64_t userId, int64_t accountId, const std::string& nameIn, AccountType type,
                            const std::string& descIn, int64_t creditLimit) {
    auto tx = db_.beginTransaction();
    const Account a = get(userId, accountId);
    const std::string name = ValidationService::requireText("Account name", nameIn, 60);
    const std::string desc = ValidationService::optionalText("Description", descIn, 200);
    validateLimit(type, creditLimit);
    if (a.balance < -creditLimit) throw BusinessRuleError("New credit limit is below the amount currently owed");
    try {
        db_.execute("UPDATE accounts SET account_name=?, account_type=?, description=?, credit_limit=? WHERE account_id=? AND user_id=?",
                    {name, toDb(type), desc, creditLimit, accountId, userId});
    } catch (const DatabaseError& e) {
        if (e.isConstraintViolation()) throw ValidationError("You already have an account named '" + name + "'");
        throw;
    }
    tx.commit();
}

void AccountManager::setDefault(int64_t userId, int64_t accountId) {
    auto tx = db_.beginTransaction();
    const Account a = get(userId, accountId);
    if (!a.isActive) throw BusinessRuleError("An inactive account cannot be the default");
    db_.execute("UPDATE accounts SET is_default=0 WHERE user_id=?", {userId});
    db_.execute("UPDATE accounts SET is_default=1 WHERE account_id=? AND user_id=?", {accountId, userId});
    tx.commit();
}

void AccountManager::deactivate(int64_t userId, int64_t accountId) {
    auto tx = db_.beginTransaction();
    const Account a = get(userId, accountId);
    if (!a.isActive) throw BusinessRuleError("Account is already inactive");
    db_.execute("UPDATE accounts SET is_active=0, is_default=0 WHERE account_id=? AND user_id=?", {accountId, userId});
    if (a.isDefault) {  // promote another active account so the user keeps a default when possible
        db_.execute(
            "UPDATE accounts SET is_default=1 WHERE account_id=(SELECT account_id FROM accounts "
            "WHERE user_id=? AND is_active=1 ORDER BY account_id LIMIT 1)",
            {userId});
    }
    tx.commit();
}

void AccountManager::reactivate(int64_t userId, int64_t accountId) {
    auto tx = db_.beginTransaction();
    const Account a = get(userId, accountId);
    if (a.isActive) throw BusinessRuleError("Account is already active");
    db_.execute("UPDATE accounts SET is_active=1 WHERE account_id=? AND user_id=?", {accountId, userId});
    if (!defaultAccount(userId)) db_.execute("UPDATE accounts SET is_default=1 WHERE account_id=?", {accountId});
    tx.commit();
}

bool AccountManager::hasHistory(int64_t userId, int64_t accountId) {
    get(userId, accountId);
    auto st = db_.prepare("SELECT 1 FROM transactions WHERE account_id=? AND user_id=? LIMIT 1", {accountId, userId});
    if (st.step()) return true;
    auto st2 = db_.prepare("SELECT 1 FROM budgets WHERE account_id=? AND user_id=? LIMIT 1", {accountId, userId});
    return st2.step();
}

void AccountManager::remove(int64_t userId, int64_t accountId) {
    auto tx = db_.beginTransaction();
    const Account a = get(userId, accountId);
    if (hasHistory(userId, accountId))
        throw BusinessRuleError("This account has history and cannot be deleted. Deactivate it instead.");
    db_.execute("DELETE FROM accounts WHERE account_id=? AND user_id=?", {accountId, userId});
    if (a.isDefault)
        db_.execute("UPDATE accounts SET is_default=1 WHERE account_id=(SELECT account_id FROM accounts WHERE user_id=? AND is_active=1 ORDER BY account_id LIMIT 1)", {userId});
    tx.commit();
}

int64_t AccountManager::balance(int64_t userId, int64_t accountId) { return get(userId, accountId).balance; }

Consolidated AccountManager::consolidated(int64_t userId, const std::string& reportingCurrency) {
    Consolidated c;
    c.currency = reportingCurrency;
    for (const Account& a : list(userId, /*includeInactive=*/false)) {
        const auto conv = currency_.convert(a.balance, a.currency, reportingCurrency);
        if (!conv) {
            c.unconverted.push_back(a.name + " (" + a.currency + ")");
            continue;
        }
        c.total += *conv;
        if (*conv >= 0) c.assets += *conv; else c.liabilities += -*conv;
    }
    return c;
}

void AccountManager::assertFundsInvariant(int64_t userId, int64_t accountId) {
    const Account a = get(userId, accountId);
    if (a.balance < -a.creditLimit) {
        throw BusinessRuleError("Insufficient funds in '" + a.name + "': the balance would drop to " +
                                money::format(a.balance, a.currency) + (a.creditLimit > 0 ? " (limit " + money::format(a.creditLimit, a.currency) + ")" : ""));
    }
}

}  // namespace et
