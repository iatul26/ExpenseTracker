#pragma once
#include <functional>
#include <optional>
#include <vector>

#include "database/DatabaseManager.h"
#include "managers/AccountManager.h"
#include "models/Transfer.h"

namespace et {

struct TransferRequest {
    int64_t sourceAccountId = 0, destinationAccountId = 0;
    int64_t amount = 0;                         // in the SOURCE account's currency
    std::optional<int64_t> exchangeRateMicro;   // required iff currencies differ
    std::string date, description;
};

class TransferManager {
public:
    TransferManager(DatabaseManager& db, AccountManager& accounts) : db_(db), accounts_(accounts) {}

    int64_t transfer(int64_t userId, const TransferRequest& r);   // atomic: both legs or nothing
    void reverse(int64_t userId, int64_t transferId);             // deletes the transfer and both legs atomically
    TransferView get(int64_t userId, int64_t transferId);
    std::vector<TransferView> search(int64_t userId, const TransferFilter& f);

    // Test hook: invoked after the first ledger leg is written, so tests can prove rollback works.
    void setFailureInjector(std::function<void()> f) { injector_ = std::move(f); }

private:
    DatabaseManager& db_;
    AccountManager& accounts_;
    std::function<void()> injector_;
};

}  // namespace et
