#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace et {

struct Transfer {
    int64_t id = 0, userId = 0, sourceAccountId = 0, destinationAccountId = 0;
    int64_t sourceAmount = 0, destinationAmount = 0;
    std::string sourceCurrency, destinationCurrency;
    int64_t exchangeRateMicro = 1'000'000;
    std::string description, date, createdAt;
};

struct TransferView {
    Transfer transfer;
    std::string sourceName, destinationName;
};

struct TransferFilter {
    std::optional<int64_t> accountId;  // matches either side
    std::optional<std::string> dateFrom, dateTo, keyword;
    bool oldestFirst = false;
};

}  // namespace et
