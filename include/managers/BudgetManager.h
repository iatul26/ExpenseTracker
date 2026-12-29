#pragma once
#include <vector>

#include "database/DatabaseManager.h"
#include "managers/AccountManager.h"
#include "managers/CategoryManager.h"
#include "models/Budget.h"
#include "services/CurrencyService.h"

namespace et {

class BudgetManager {
public:
    BudgetManager(DatabaseManager& db, AccountManager& accounts, CategoryManager& categories, CurrencyService& currency)
        : db_(db), accounts_(accounts), categories_(categories), currency_(currency) {}

    BudgetSetResult set(int64_t userId, const BudgetInput& in);   // creates or updates the budget for that scope+month
    void updateAmount(int64_t userId, int64_t budgetId, int64_t amount);
    void remove(int64_t userId, int64_t budgetId);
    BudgetStatus status(int64_t userId, int64_t budgetId);
    std::vector<BudgetStatus> list(int64_t userId, int month, int year);
    // Budgets affected by a given expense that are at Warning level or worse (for post-entry notifications).
    std::vector<BudgetStatus> alertsFor(int64_t userId, int64_t accountId, int64_t categoryId, const std::string& date);

    static BudgetLevel levelFor(int64_t spent, int64_t budget);

private:
    BudgetStatus compute(const Budget& b);
    DatabaseManager& db_;
    AccountManager& accounts_;
    CategoryManager& categories_;
    CurrencyService& currency_;
};

}  // namespace et
