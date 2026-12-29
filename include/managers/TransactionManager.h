#pragma once
#include <vector>

#include "database/DatabaseManager.h"
#include "managers/AccountManager.h"
#include "managers/CategoryManager.h"
#include "models/Transaction.h"

namespace et {

// Income and expense processing plus the unified ledger search. Transfer legs are created only by
// TransferManager. Balances are never stored: each change is validated by re-deriving the balance from
// the ledger inside the same DB transaction, and rolled back if any account would breach its limit.
class TransactionManager {
public:
    TransactionManager(DatabaseManager& db, AccountManager& accounts, CategoryManager& categories)
        : db_(db), accounts_(accounts), categories_(categories) {}

    int64_t add(int64_t userId, const TransactionInput& in);
    void edit(int64_t userId, int64_t transactionId, const TransactionInput& in);  // type cannot change
    void remove(int64_t userId, int64_t transactionId);
    TransactionView get(int64_t userId, int64_t transactionId);
    std::vector<TransactionView> search(int64_t userId, const TransactionFilter& f);
    std::vector<std::string> paymentMethods();

private:
    void validateInput(int64_t userId, const TransactionInput& in, const Account& acct);
    DatabaseManager& db_;
    AccountManager& accounts_;
    CategoryManager& categories_;
};

}  // namespace et
