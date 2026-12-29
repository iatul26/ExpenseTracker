#pragma once
#include <optional>
#include <string>
#include <vector>

#include "database/DatabaseManager.h"
#include "models/Account.h"
#include "services/CurrencyService.h"

namespace et {

struct NewAccount {
    std::string name;
    AccountType type = AccountType::Cash;
    int64_t openingBalance = 0;  // negative allowed for credit cards / overdrawn accounts (within credit limit)
    std::string currency = "INR";
    std::string description;
    int64_t creditLimit = 0;
};

struct Consolidated {
    std::string currency;
    int64_t total = 0;        // net: assets - liabilities, in reporting currency
    int64_t assets = 0;       // sum of positive balances
    int64_t liabilities = 0;  // sum of amounts owed (negative balances), positive number
    std::vector<std::string> unconverted;  // accounts skipped because no exchange rate is stored
};

class AccountManager {
public:
    AccountManager(DatabaseManager& db, CurrencyService& currency) : db_(db), currency_(currency) {}

    int64_t create(int64_t userId, const NewAccount& a);
    Account get(int64_t userId, int64_t accountId);  // includes derived balance; NotFoundError if not owned
    std::vector<Account> list(int64_t userId, bool includeInactive = true);
    std::vector<Account> search(int64_t userId, const std::string& term);
    std::optional<Account> defaultAccount(int64_t userId);
    void update(int64_t userId, int64_t accountId, const std::string& name, AccountType type,
                const std::string& description, int64_t creditLimit);
    void setDefault(int64_t userId, int64_t accountId);
    void deactivate(int64_t userId, int64_t accountId);
    void reactivate(int64_t userId, int64_t accountId);
    void remove(int64_t userId, int64_t accountId);  // only when the account has no history
    bool hasHistory(int64_t userId, int64_t accountId);
    int64_t balance(int64_t userId, int64_t accountId);
    Consolidated consolidated(int64_t userId, const std::string& reportingCurrency);
    // Throws BusinessRuleError if the account's ledger balance is below -creditLimit. Call inside a DB transaction.
    void assertFundsInvariant(int64_t userId, int64_t accountId);

private:
    DatabaseManager& db_;
    CurrencyService& currency_;
};

}  // namespace et
