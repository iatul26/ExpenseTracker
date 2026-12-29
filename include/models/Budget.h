#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace et {

struct Budget {
    int64_t id = 0, userId = 0;
    std::optional<int64_t> accountId, categoryId;  // both empty = overall monthly budget
    int64_t amount = 0;
    std::string currency = "INR";
    int month = 1, year = 2000;
};

enum class BudgetLevel { Normal, Halfway, Warning, Reached, Exceeded };

struct BudgetStatus {
    Budget budget;
    std::string accountName, categoryName;
    int64_t spent = 0;      // in budget currency
    int64_t remaining = 0;  // may be negative
    int percent = 0;        // floor(spent*100/budget)
    BudgetLevel level = BudgetLevel::Normal;
    bool ratesMissing = false;  // some spending could not be converted and is NOT included
    std::string label() const;
    std::string message() const;
};

struct BudgetInput {
    std::optional<int64_t> accountId, categoryId;
    int64_t amount = 0;
    std::string currency = "INR";  // ignored (taken from the account) when accountId is set
    int month = 1, year = 2000;
};

struct BudgetSetResult {
    int64_t budgetId = 0;
    bool created = false;
    std::vector<std::string> warnings;
};

}  // namespace et
