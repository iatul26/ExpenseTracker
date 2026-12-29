#pragma once
#include <string>
#include <vector>

#include "database/DatabaseManager.h"
#include "managers/AccountManager.h"
#include "managers/BudgetManager.h"
#include "managers/TransactionManager.h"
#include "models/Transaction.h"
#include "services/CurrencyService.h"

namespace et {

enum class Granularity { Daily, Weekly, Monthly, Yearly };

struct ReportRow {
    std::string label;
    int64_t amount = 0;  // minor units of the report's currency
    int64_t share = 0;   // per-mille of total (for category analysis); 0 otherwise
};

struct Report {
    std::string title, currency;
    std::vector<ReportRow> rows;
    int64_t total = 0;
    std::vector<std::string> warnings;  // e.g. amounts skipped because no exchange rate is stored
};

struct AccountPeriodRow {
    std::string account, currency;  // amounts are in the ACCOUNT's own currency (never mixed)
    int64_t income = 0, expense = 0, transfersIn = 0, transfersOut = 0;
};

struct StatementLine {
    std::string date, type, description, category;
    int64_t amount = 0;   // signed effect on the balance
    int64_t balance = 0;  // running balance after this line
    int64_t transactionId = 0;
};

struct AccountStatement {
    Account account;
    std::string from, to;
    int64_t openingBalance = 0;  // balance at start of 'from'
    int64_t closingBalance = 0;
    int64_t totalIn = 0, totalOut = 0;
    std::vector<StatementLine> lines;
};

struct IncomeVsExpense {
    std::string currency;
    int64_t income = 0, expense = 0, savings = 0;
    std::vector<std::string> warnings;
};

struct AnnualSummary {
    int year = 0;
    IncomeVsExpense totals;
    std::vector<ReportRow> monthlySavings;   // 12 rows: label = month, amount = income - expense
    Report topExpenseCategories;
    Report incomeByCategory;
};

struct Dashboard {
    std::string reportingCurrency;
    Consolidated position;
    std::vector<Account> accounts;
    int activeAccounts = 0;
    int64_t totalIncome = 0, totalExpenses = 0;
    int64_t monthIncome = 0, monthExpenses = 0, monthSavings = 0;
    std::string topCategory;  // highest-spending expense category this month ("" if none)
    int64_t topCategoryAmount = 0;
    std::vector<TransactionView> recent;
    std::vector<BudgetStatus> budgets;
    std::vector<std::string> warnings;
};

// All reports count only INCOME and EXPENSE rows. Transfer legs are excluded from income/expense totals by
// construction (they have their own types) and appear only in account statements, where they move the balance.
class ReportGenerator {
public:
    ReportGenerator(DatabaseManager& db, AccountManager& accounts, BudgetManager& budgets, TransactionManager& transactions,
                    CurrencyService& currency)
        : db_(db), accounts_(accounts), budgets_(budgets), transactions_(transactions), currency_(currency) {}

    Report periodTotals(int64_t userId, TransactionType type, Granularity g, const std::string& from, const std::string& to,
                        const std::string& reportingCurrency);
    Report byAccount(int64_t userId, TransactionType type, const std::string& from, const std::string& to, const std::string& reportingCurrency);
    Report byCategory(int64_t userId, TransactionType type, const std::string& from, const std::string& to, const std::string& reportingCurrency);
    std::vector<AccountPeriodRow> accountIncomeExpense(int64_t userId, const std::string& from, const std::string& to);
    AccountStatement accountStatement(int64_t userId, int64_t accountId, const std::string& from, const std::string& to);
    Report accountBalanceHistory(int64_t userId, int64_t accountId, const std::string& from, const std::string& to);  // end-of-day balances
    IncomeVsExpense incomeVsExpense(int64_t userId, const std::string& from, const std::string& to, const std::string& reportingCurrency);
    Report monthlySavings(int64_t userId, int year, const std::string& reportingCurrency);
    AnnualSummary annualSummary(int64_t userId, int year, const std::string& reportingCurrency);
    Report categorySpendingAnalysis(int64_t userId, const std::string& from, const std::string& to, const std::string& reportingCurrency);
    Consolidated totalFinancialPosition(int64_t userId, const std::string& reportingCurrency);
    std::vector<BudgetStatus> budgetUtilization(int64_t userId, int month, int year);
    Dashboard dashboard(int64_t userId, const std::string& reportingCurrency);

private:
    // Runs a query returning (label, currency, total) rows and folds them into the reporting currency.
    Report aggregate(const std::string& title, const std::string& sql, const std::vector<Param>& params, const std::string& reportingCurrency);
    DatabaseManager& db_;
    AccountManager& accounts_;
    BudgetManager& budgets_;
    TransactionManager& transactions_;
    CurrencyService& currency_;
};

}  // namespace et
