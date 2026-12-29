#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/ExpenseTracker.h"

namespace et {

// Console user interface. Contains NO business rules: it collects input, calls managers and prints results.
class Menu {
public:
    explicit Menu(ExpenseTracker& app);
    int run();

private:
    struct InputClosed {};  // stdin hit EOF

    // ---- screens
    void authMenu();
    void doRegister();
    void doLogin();
    void dashboardMenu();
    void showDashboard();
    void accountMenu();
    void transactionMenu(TransactionType type);  // income or expense management
    void transferMenu();
    void historyMenu();
    void categoryMenu();
    void budgetMenu();
    void reportsMenu();
    void searchMenu();
    void profileMenu();
    void exchangeRateMenu();

    // ---- account helpers
    void createAccount();
    void showAccountDetails();
    void updateAccount();
    void showAccounts(const std::vector<Account>& accts);
    void showAccountTransactions();

    // ---- transaction helpers
    void addTransaction(TransactionType type);
    void editTransaction(TransactionType type);
    void deleteTransaction(TransactionType type);
    void listTransactions(const TransactionFilter& f);
    TransactionFilter promptFilter(std::vector<TransactionType> types);
    void printTransactions(const std::vector<TransactionView>& v);
    std::string pickPaymentMethod(const std::string& current = "");
    std::optional<int64_t> pickAccountOrDefault(const std::string& prompt);

    // ---- transfer / budget / report helpers
    void doTransfer();
    void printTransfers(const std::vector<TransferView>& v);
    void showBudgets(int month, int year);
    void printReport(const Report& r, bool showShare = false);
    void incomeExpensePeriodReport(TransactionType type);
    std::pair<std::string, std::string> askRange();

    // ---- console I/O
    std::string ask(const std::string& prompt);
    std::string askDefault(const std::string& prompt, const std::string& current);
    int64_t askInt(const std::string& prompt, int64_t lo, int64_t hi);
    int64_t askId(const std::string& prompt);
    int64_t askMoney(const std::string& prompt, bool allowNegative = false);
    std::string askDate(const std::string& prompt, bool defaultToday = true);
    std::string askPassword(const std::string& prompt);
    bool confirm(const std::string& prompt);
    int choose(const std::string& title, const std::vector<std::string>& items, const std::string& zeroLabel);
    void pause();
    void banner(const std::string& title);
    void table(const std::vector<std::string>& headers, const std::vector<std::vector<std::string>>& rows,
               const std::vector<bool>& rightAlign);
    void guarded(const std::function<void()>& fn);
    int64_t uid() { return app_.session().currentUserId(); }

    ExpenseTracker& app_;
    std::string reportingCurrency_ = CurrencyService::kBase;
};

}  // namespace et
