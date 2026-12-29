#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "database/DatabaseManager.h"

namespace et {

struct ExchangeRate {
    std::string from, to;
    int64_t rateMicro = 0;
    std::string updatedAt;
};

// Explicitly stored exchange rates. Nothing is ever converted implicitly: a missing rate yields nullopt.
class CurrencyService {
public:
    explicit CurrencyService(DatabaseManager& db) : db_(db) {}
    static constexpr const char* kBase = "INR";

    bool isKnown(const std::string& code);                 // INR, or any currency appearing in a stored rate
    std::optional<int64_t> rateMicro(const std::string& from, const std::string& to);  // direct, else inverse
    std::optional<int64_t> convert(int64_t amount, const std::string& from, const std::string& to);
    void setRate(const std::string& from, const std::string& to, int64_t rateMicro);
    std::vector<ExchangeRate> listRates();

private:
    DatabaseManager& db_;
};

}  // namespace et
