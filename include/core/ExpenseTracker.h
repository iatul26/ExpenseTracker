#pragma once
#include <string>

#include "database/DatabaseManager.h"
#include "managers/AccountManager.h"
#include "managers/BudgetManager.h"
#include "managers/CategoryManager.h"
#include "managers/TransactionManager.h"
#include "managers/TransferManager.h"
#include "managers/UserManager.h"
#include "reports/ReportGenerator.h"
#include "services/AuthenticationService.h"
#include "services/CurrencyService.h"
#include "services/SessionManager.h"

namespace et {

// Composition root: owns the database and wires every service/manager together (dependency injection).
// A future Qt UI would construct this same object and call the managers directly - no business logic lives in the UI.
class ExpenseTracker {
public:
    explicit ExpenseTracker(const std::string& dbPath,
                            AuthenticationService::Strength strength = AuthenticationService::Strength::Standard);

    DatabaseManager& db() { return db_; }
    AuthenticationService& auth() { return auth_; }
    SessionManager& session() { return session_; }
    CurrencyService& currency() { return currency_; }
    UserManager& users() { return users_; }
    AccountManager& accounts() { return accounts_; }
    CategoryManager& categories() { return categories_; }
    TransactionManager& transactions() { return transactions_; }
    TransferManager& transfers() { return transfers_; }
    BudgetManager& budgets() { return budgets_; }
    ReportGenerator& reports() { return reports_; }

    int run();  // launches the console UI

private:
    DatabaseManager db_;
    AuthenticationService auth_;
    SessionManager session_;
    CurrencyService currency_;
    CategoryManager categories_;
    UserManager users_;
    AccountManager accounts_;
    TransactionManager transactions_;
    TransferManager transfers_;
    BudgetManager budgets_;
    ReportGenerator reports_;
};

}  // namespace et
