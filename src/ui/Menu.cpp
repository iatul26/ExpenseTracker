#include "ui/Menu.h"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

#include "services/ValidationService.h"
#include "util/DateUtil.h"
#include "util/Errors.h"
#include "util/Money.h"

namespace et {

namespace {
constexpr int kWidth = 78;

size_t displayWidth(const std::string& s) {  // count UTF-8 code points
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}
std::string pad(const std::string& s, size_t w, bool right) {
    const size_t dw = displayWidth(s);
    if (dw >= w) return s;
    return right ? std::string(w - dw, ' ') + s : s + std::string(w - dw, ' ');
}
std::string clip(const std::string& s, size_t w) {
    if (displayWidth(s) <= w) return s;
    size_t count = 0, i = 0;
    for (; i < s.size() && count < w - 1; ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) ++count;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    return s.substr(0, i) + "~";
}
std::string fmt(int64_t v, const std::string& cur) { return money::format(v, cur); }
std::string typeLabel(TransactionType t) {
    switch (t) {
        case TransactionType::Income: return "Income";
        case TransactionType::Expense: return "Expense";
        case TransactionType::TransferIn: return "Transfer In";
        default: return "Transfer Out";
    }
}
std::string bar(int percent) {
    const int filled = std::min(20, std::max(0, percent / 5));
    return "[" + std::string(filled, '#') + std::string(20 - filled, '-') + "]";
}
}  // namespace

Menu::Menu(ExpenseTracker& app) : app_(app) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
}

// ============================ console I/O ============================

std::string Menu::ask(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) throw InputClosed{};
    return ValidationService::trim(line);
}

std::string Menu::askDefault(const std::string& prompt, const std::string& current) {
    const std::string v = ask(prompt + " [" + current + "]: ");
    return v.empty() ? current : v;
}

int64_t Menu::askInt(const std::string& prompt, int64_t lo, int64_t hi) {
    for (;;) {
        const std::string s = ask(prompt);
        try {
            size_t pos = 0;
            const long long v = std::stoll(s, &pos);
            if (pos == s.size() && v >= lo && v <= hi) return v;
        } catch (...) {}
        std::cout << "  Please enter a whole number between " << lo << " and " << hi << ".\n";
    }
}

int64_t Menu::askId(const std::string& prompt) { return askInt(prompt, 1, INT64_MAX); }

int64_t Menu::askMoney(const std::string& prompt, bool allowNegative) {
    for (;;) {
        if (auto v = money::parse(ask(prompt), allowNegative)) return *v;
        std::cout << "  Enter an amount like 1500 or 1500.50 (max 2 decimals" << (allowNegative ? "" : ", no negatives") << ").\n";
    }
}

std::string Menu::askDate(const std::string& prompt, bool defaultToday) {
    for (;;) {
        std::string s = ask(prompt + (defaultToday ? " (YYYY-MM-DD, Enter = today): " : " (YYYY-MM-DD): "));
        if (s.empty() && defaultToday) return date::today();
        if (date::isValid(s)) return s;
        std::cout << "  Invalid date. Use YYYY-MM-DD, e.g. 2026-03-15.\n";
    }
}

std::string Menu::askPassword(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string pw;
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(h, &mode);
    SetConsoleMode(h, mode & ~ENABLE_ECHO_INPUT);
    const bool ok = static_cast<bool>(std::getline(std::cin, pw));
    SetConsoleMode(h, mode);
#else
    termios oldt{};
    const bool tty = isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &oldt) == 0;
    if (tty) {
        termios t = oldt;
        t.c_lflag &= ~static_cast<tcflag_t>(ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &t);
    }
    const bool ok = static_cast<bool>(std::getline(std::cin, pw));
    if (tty) tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
#endif
    std::cout << "\n";
    if (!ok) throw InputClosed{};
    if (!pw.empty() && pw.back() == '\r') pw.pop_back();
    return pw;
}

bool Menu::confirm(const std::string& prompt) {
    for (;;) {
        std::string s = ask(prompt + " (y/n): ");
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        if (s == "y" || s == "yes") return true;
        if (s == "n" || s == "no") return false;
    }
}

int Menu::choose(const std::string& title, const std::vector<std::string>& items, const std::string& zeroLabel) {
    banner(title);
    for (size_t i = 0; i < items.size(); ++i) std::cout << std::setw(3) << i + 1 << ". " << items[i] << "\n";
    std::cout << std::setw(3) << 0 << ". " << zeroLabel << "\n\n";
    return static_cast<int>(askInt("Select an option: ", 0, static_cast<int64_t>(items.size())));
}

void Menu::pause() { ask("\nPress Enter to continue..."); }

void Menu::banner(const std::string& title) {
    std::cout << "\n" << std::string(kWidth, '=') << "\n " << title << "\n" << std::string(kWidth, '=') << "\n";
}

void Menu::table(const std::vector<std::string>& headers, const std::vector<std::vector<std::string>>& rows,
                 const std::vector<bool>& right) {
    std::vector<size_t> w(headers.size());
    for (size_t c = 0; c < headers.size(); ++c) {
        w[c] = displayWidth(headers[c]);
        for (const auto& r : rows) w[c] = std::max(w[c], displayWidth(r[c]));
    }
    auto line = [&](const std::vector<std::string>& cells) {
        for (size_t c = 0; c < cells.size(); ++c) std::cout << (c ? "  " : " ") << pad(cells[c], w[c], right[c]);
        std::cout << "\n";
    };
    line(headers);
    size_t total = 1;
    for (size_t x : w) total += x + 2;
    std::cout << " " << std::string(total - 2, '-') << "\n";
    for (const auto& r : rows) line(r);
}

void Menu::guarded(const std::function<void()>& fn) {
    try {
        fn();
    } catch (const InputClosed&) {
        throw;
    } catch (const NotFoundError& e) {
        std::cout << "\n  Not found: " << e.what() << "\n";
    } catch (const AppError& e) {
        std::cout << "\n  Error: " << e.what() << "\n";
    } catch (const std::exception& e) {
        std::cout << "\n  Unexpected error: " << e.what() << "\n";
    }
}

// ============================ entry / auth ============================

int Menu::run() {
    try {
        authMenu();
    } catch (const InputClosed&) {
        std::cout << "\n";
    }
    if (app_.session().isLoggedIn()) app_.session().logout();
    std::cout << "Goodbye!\n";
    return 0;
}

void Menu::authMenu() {
    for (;;) {
        const int c = choose("PERSONAL EXPENSE TRACKER", {"Register", "Login"}, "Exit");
        if (c == 0) return;
        guarded([&] {
            if (c == 1) doRegister();
            else doLogin();
        });
        if (app_.session().isLoggedIn()) dashboardMenu();
    }
}

void Menu::doRegister() {
    banner("REGISTER");
    const std::string name = ask("Full name: ");
    const std::string username = ask("Username: ");
    const std::string email = ask("Email: ");
    const std::string pw = askPassword("Password (min 8 chars, letters + digits): ");
    if (pw != askPassword("Confirm password: ")) throw ValidationError("Passwords do not match");
    const User u = app_.users().registerUser(name, username, email, pw);
    std::cout << "\n  Registered. Welcome, " << u.fullName << "! Default categories were created.\n";
    std::cout << "  Log in, then create your first account (e.g. Cash) under Account Management.\n";
}

void Menu::doLogin() {
    banner("LOGIN");
    const std::string username = ask("Username: ");
    const std::string pw = askPassword("Password: ");
    const User u = app_.users().login(username, pw);
    app_.session().login(u);
    std::cout << "\n  Welcome back, " << u.fullName << ".\n";
}

void Menu::dashboardMenu() {
    showDashboard();
    for (;;) {
        if (!app_.session().isLoggedIn()) {
            std::cout << "\n  Session expired. Please log in again.\n";
            return;
        }
        const int c = choose("MAIN DASHBOARD",
                             {"Financial Overview", "Account Management", "Income Management", "Expense Management",
                              "Transfer Between Accounts", "Transaction History", "Category Management", "Budget Management",
                              "Reports and Analytics", "Search and Filter", "User Profile"},
                             "Logout");
        if (c == 0) {
            app_.session().logout();
            std::cout << "\n  Logged out.\n";
            return;
        }
        guarded([&] {
            switch (c) {
                case 1: showDashboard(); pause(); break;
                case 2: accountMenu(); break;
                case 3: transactionMenu(TransactionType::Income); break;
                case 4: transactionMenu(TransactionType::Expense); break;
                case 5: transferMenu(); break;
                case 6: historyMenu(); break;
                case 7: categoryMenu(); break;
                case 8: budgetMenu(); break;
                case 9: reportsMenu(); break;
                case 10: searchMenu(); break;
                case 11: profileMenu(); break;
            }
        });
    }
}

void Menu::showDashboard() {
    const Dashboard d = app_.reports().dashboard(uid(), reportingCurrency_);
    const std::string cur = d.reportingCurrency;
    banner("PERSONAL FINANCE DASHBOARD  (" + cur + ")");
    std::cout << " Total balance (net): " << fmt(d.position.total, cur) << "   [assets " << fmt(d.position.assets, cur)
              << ", owed " << fmt(d.position.liabilities, cur) << "]\n";
    std::cout << " Total income:        " << fmt(d.totalIncome, cur) << "\n";
    std::cout << " Total expenses:      " << fmt(d.totalExpenses, cur) << "\n";
    std::cout << " Active accounts:     " << d.activeAccounts << "\n";
    for (const auto& w : d.warnings) std::cout << " ! " << w << "\n";

    std::cout << "\n ACCOUNTS\n";
    if (d.accounts.empty()) std::cout << " (none yet - create one under Account Management)\n";
    else showAccounts(d.accounts);

    std::cout << "\n THIS MONTH (" << date::monthStart(date::currentYear(), date::currentMonth()).substr(0, 7) << ")\n";
    std::cout << " Income: " << fmt(d.monthIncome, cur) << "   Expenses: " << fmt(d.monthExpenses, cur)
              << "   Savings: " << fmt(d.monthSavings, cur) << "\n";
    if (!d.topCategory.empty()) std::cout << " Highest spending category: " << d.topCategory << " (" << fmt(d.topCategoryAmount, cur) << ")\n";

    if (!d.budgets.empty()) {
        std::cout << "\n BUDGET UTILIZATION\n";
        for (const auto& b : d.budgets)
            std::cout << " " << pad(b.label(), 28, false) << " " << bar(b.percent) << " " << std::setw(3) << b.percent << "%  " << b.message() << "\n";
    }
    if (!d.recent.empty()) {
        std::cout << "\n RECENT TRANSACTIONS\n";
        printTransactions(d.recent);
    }
}

// ============================ accounts ============================

void Menu::showAccounts(const std::vector<Account>& accts) {
    std::vector<std::vector<std::string>> rows;
    for (const auto& a : accts) {
        std::string flags = a.isDefault ? "default" : "";
        if (!a.isActive) flags = "INACTIVE";
        rows.push_back({std::to_string(a.id), a.name, displayName(a.type), a.currency, fmt(a.balance, a.currency), flags});
    }
    table({"ID", "Name", "Type", "Cur", "Balance", "Status"}, rows, {true, false, false, false, true, false});
}

void Menu::accountMenu() {
    for (;;) {
        const int c = choose("ACCOUNT MANAGEMENT",
                             {"Create New Account", "View All Accounts", "View Account Details", "Update Account",
                              "Set Default Account", "View Account Balance", "View Account Transactions", "Deactivate Account",
                              "Reactivate Account", "Search Accounts", "Exchange Rates / Reporting Currency"},
                             "Back to Dashboard");
        if (c == 0) return;
        guarded([&] {
            switch (c) {
                case 1: createAccount(); break;
                case 2: showAccounts(app_.accounts().list(uid())); break;
                case 3: showAccountDetails(); break;
                case 4: updateAccount(); break;
                case 5: {
                    showAccounts(app_.accounts().list(uid(), false));
                    app_.accounts().setDefault(uid(), askId("Account ID to make default: "));
                    std::cout << "  Default account updated.\n";
                    break;
                }
                case 6: {
                    showAccounts(app_.accounts().list(uid()));
                    const Account a = app_.accounts().get(uid(), askId("Account ID: "));
                    std::cout << "  " << a.name << " balance: " << fmt(a.balance, a.currency) << "\n";
                    break;
                }
                case 7: showAccountTransactions(); break;
                case 8: {
                    showAccounts(app_.accounts().list(uid(), false));
                    const int64_t id = askId("Account ID to deactivate: ");
                    if (confirm("Deactivate this account? History is kept; no new transactions are allowed")) {
                        app_.accounts().deactivate(uid(), id);
                        std::cout << "  Account deactivated.\n";
                    }
                    break;
                }
                case 9: {
                    showAccounts(app_.accounts().list(uid()));
                    app_.accounts().reactivate(uid(), askId("Account ID to reactivate: "));
                    std::cout << "  Account reactivated.\n";
                    break;
                }
                case 10: showAccounts(app_.accounts().search(uid(), ask("Search term: "))); break;
                case 11: exchangeRateMenu(); break;
            }
        });
        if (c != 11) pause();
    }
}

void Menu::createAccount() {
    banner("CREATE ACCOUNT");
    NewAccount a;
    a.name = ask("Account name: ");
    const std::vector<AccountType> types = {AccountType::Cash, AccountType::Savings, AccountType::Bank, AccountType::Current,
                                            AccountType::DigitalWallet, AccountType::CreditCard, AccountType::Other};
    for (size_t i = 0; i < types.size(); ++i) std::cout << "  " << i + 1 << ". " << displayName(types[i]) << "\n";
    a.type = types[static_cast<size_t>(askInt("Account type: ", 1, static_cast<int64_t>(types.size()))) - 1];
    a.currency = askDefault("Currency", "INR");
    std::transform(a.currency.begin(), a.currency.end(), a.currency.begin(), [](unsigned char c) { return std::toupper(c); });
    if (a.type == AccountType::CreditCard) {
        a.creditLimit = askMoney("Credit limit: ");
        std::cout << "  Opening balance for a card is what you currently OWE as a negative number (e.g. -2500), or 0.\n";
        a.openingBalance = askMoney("Opening balance: ", true);
    } else {
        a.openingBalance = askMoney("Opening balance: ", true);
        const std::string od = ask("Overdraft limit (Enter = none): ");
        if (!od.empty()) {
            const auto v = money::parse(od);
            if (!v) throw ValidationError("Invalid overdraft limit");
            a.creditLimit = *v;
        }
    }
    a.description = ask("Description (optional): ");
    const int64_t id = app_.accounts().create(uid(), a);
    std::cout << "  Account created with ID " << id << ".\n";
}

void Menu::showAccountDetails() {
    showAccounts(app_.accounts().list(uid()));
    const Account a = app_.accounts().get(uid(), askId("Account ID: "));
    banner("ACCOUNT DETAILS");
    std::cout << " ID:              " << a.id << "\n Name:            " << a.name << "\n Type:            " << displayName(a.type)
              << "\n Currency:        " << a.currency << "\n Opening balance: " << fmt(a.openingBalance, a.currency)
              << "\n Current balance: " << fmt(a.balance, a.currency);
    if (a.creditLimit > 0) {
        std::cout << "\n Credit limit:    " << fmt(a.creditLimit, a.currency) << "\n Amount owed:     " << fmt(a.amountOwed(), a.currency)
                  << "\n Available:       " << fmt(a.availableFunds(), a.currency);
    }
    std::cout << "\n Status:          " << (a.isActive ? "Active" : "Inactive") << (a.isDefault ? " (default)" : "")
              << "\n Created:         " << a.createdAt << "\n Description:     " << a.description << "\n";
}

void Menu::updateAccount() {
    showAccounts(app_.accounts().list(uid()));
    const Account a = app_.accounts().get(uid(), askId("Account ID to update: "));
    std::cout << "  (Currency and opening balance cannot be changed. Press Enter to keep a value.)\n";
    const std::string name = askDefault("Name", a.name);
    const std::string desc = askDefault("Description", a.description);
    int64_t limit = a.creditLimit;
    const std::string l = ask("Credit/overdraft limit [" + money::format(a.creditLimit, a.currency) + "]: ");
    if (!l.empty()) {
        const auto v = money::parse(l);
        if (!v) throw ValidationError("Invalid limit");
        limit = *v;
    }
    app_.accounts().update(uid(), a.id, name, a.type, desc, limit);
    std::cout << "  Account updated.\n";
}

void Menu::showAccountTransactions() {
    showAccounts(app_.accounts().list(uid()));
    const int64_t id = askId("Account ID: ");
    app_.accounts().get(uid(), id);
    TransactionFilter f;
    f.accountId = id;
    listTransactions(f);
}

void Menu::exchangeRateMenu() {
    for (;;) {
        const int c = choose("EXCHANGE RATES  (reporting currency: " + reportingCurrency_ + ")",
                             {"View stored rates", "Add / update a rate", "Change reporting currency"}, "Back");
        if (c == 0) return;
        guarded([&] {
            if (c == 1) {
                std::vector<std::vector<std::string>> rows;
                for (const auto& r : app_.currency().listRates()) rows.push_back({r.from, r.to, money::formatRate(r.rateMicro), r.updatedAt});
                if (rows.empty()) std::cout << "  No rates stored. Only INR is available until you add one.\n";
                else table({"From", "To", "Rate", "Updated"}, rows, {false, false, true, false});
            } else if (c == 2) {
                std::string from = ask("From currency (e.g. USD): "), to = ask("To currency (e.g. INR): ");
                std::transform(from.begin(), from.end(), from.begin(), [](unsigned char x) { return std::toupper(x); });
                std::transform(to.begin(), to.end(), to.begin(), [](unsigned char x) { return std::toupper(x); });
                const auto rate = money::parseRateMicro(ask("Rate (1 " + from + " = ? " + to + "): "));
                if (!rate) throw ValidationError("Invalid rate (positive, up to 6 decimals)");
                app_.currency().setRate(from, to, *rate);
                std::cout << "  Rate saved.\n";
            } else {
                std::string cur = ask("Reporting currency: ");
                std::transform(cur.begin(), cur.end(), cur.begin(), [](unsigned char x) { return std::toupper(x); });
                ValidationService::currencyCode(cur);
                if (!app_.currency().isKnown(cur)) throw ValidationError("Unknown currency; add an exchange rate for it first");
                reportingCurrency_ = cur;
                std::cout << "  Reporting currency set to " << cur << " for this session.\n";
            }
        });
    }
}

// ============================ income / expense ============================

std::optional<int64_t> Menu::pickAccountOrDefault(const std::string& prompt) {
    const auto accts = app_.accounts().list(uid(), false);
    if (accts.empty()) throw BusinessRuleError("You have no active accounts. Create one first.");
    showAccounts(accts);
    const std::string s = ask(prompt + " (Enter = default account): ");
    if (s.empty()) return std::nullopt;
    try {
        return std::stoll(s);
    } catch (...) {
        throw ValidationError("Invalid account ID");
    }
}

std::string Menu::pickPaymentMethod(const std::string& current) {
    const auto methods = app_.transactions().paymentMethods();
    for (size_t i = 0; i < methods.size(); ++i) std::cout << "  " << i + 1 << ". " << methods[i] << "\n";
    const std::string s = ask(current.empty() ? "Payment method: " : "Payment method [" + current + "]: ");
    if (s.empty()) return current.empty() ? "Other" : current;
    try {
        const long long i = std::stoll(s);
        if (i >= 1 && i <= static_cast<long long>(methods.size())) return methods[static_cast<size_t>(i) - 1];
    } catch (...) {}
    throw ValidationError("Invalid payment method choice");
}

void Menu::transactionMenu(TransactionType type) {
    const std::string n = type == TransactionType::Income ? "Income" : "Expense";
    for (;;) {
        const int c = choose(n == "Income" ? "INCOME MANAGEMENT" : "EXPENSE MANAGEMENT",
                             {"Add " + n, "Edit " + n, "Delete " + n, "View All " + n, "Search " + n, "Filter / Sort " + n}, "Back");
        if (c == 0) return;
        guarded([&] {
            TransactionFilter f;
            f.types = {type};
            switch (c) {
                case 1: addTransaction(type); break;
                case 2: editTransaction(type); break;
                case 3: deleteTransaction(type); break;
                case 4: listTransactions(f); break;
                case 5: f.keyword = ask("Search (description, amount, account, category, date): "); listTransactions(f); break;
                case 6: listTransactions(promptFilter({type})); break;
            }
        });
        pause();
    }
}

void Menu::addTransaction(TransactionType type) {
    banner(type == TransactionType::Income ? "ADD INCOME" : "ADD EXPENSE");
    TransactionInput in;
    in.type = type;
    in.accountId = pickAccountOrDefault("Account ID");
    const auto cats = app_.categories().list(uid(), type == TransactionType::Income ? CategoryType::Income : CategoryType::Expense);
    for (const auto& c : cats) std::cout << "  " << std::setw(4) << c.id << "  " << c.name << "\n";
    in.categoryId = askId("Category ID: ");
    in.amount = askMoney("Amount: ");
    in.description = ask("Description: ");
    in.date = askDate("Date");
    in.paymentMethod = pickPaymentMethod();
    const int64_t id = app_.transactions().add(uid(), in);
    const TransactionView v = app_.transactions().get(uid(), id);
    const Account a = app_.accounts().get(uid(), v.tx.accountId);
    std::cout << "  Saved (ID " << id << "). " << a.name << " balance is now " << fmt(a.balance, a.currency) << ".\n";
    if (type == TransactionType::Expense) {
        for (const auto& b : app_.budgets().alertsFor(uid(), v.tx.accountId, in.categoryId, in.date))
            std::cout << "  ! Budget '" << b.label() << "': " << b.percent << "% used - " << b.message() << " (remaining "
                      << fmt(b.remaining, b.budget.currency) << ")\n";
    }
}

void Menu::editTransaction(TransactionType type) {
    TransactionFilter f;
    f.types = {type};
    f.limit = 15;
    printTransactions(app_.transactions().search(uid(), f));
    const TransactionView old = app_.transactions().get(uid(), askId("Transaction ID to edit: "));
    if (old.tx.type != type) throw ValidationError("That is not an " + std::string(type == TransactionType::Income ? "income" : "expense") + " entry");
    std::cout << "  Press Enter to keep the current value.\n";
    TransactionInput in;
    in.type = type;
    in.accountId = std::stoll(askDefault("Account ID", std::to_string(old.tx.accountId)));
    in.categoryId = std::stoll(askDefault("Category ID", std::to_string(*old.tx.categoryId)));
    const std::string amt = ask("Amount [" + money::format(old.tx.amount, old.tx.currency) + "]: ");
    if (amt.empty()) in.amount = old.tx.amount;
    else if (auto v = money::parse(amt)) in.amount = *v;
    else throw ValidationError("Invalid amount");
    in.description = askDefault("Description", old.tx.description);
    in.date = askDefault("Date", old.tx.date);
    in.paymentMethod = pickPaymentMethod(old.tx.paymentMethod);
    app_.transactions().edit(uid(), old.tx.id, in);
    std::cout << "  Updated. Account balances were recalculated from the ledger.\n";
}

void Menu::deleteTransaction(TransactionType type) {
    TransactionFilter f;
    f.types = {type};
    f.limit = 15;
    printTransactions(app_.transactions().search(uid(), f));
    const int64_t id = askId("Transaction ID to delete: ");
    const TransactionView v = app_.transactions().get(uid(), id);
    if (v.tx.type != type) throw ValidationError("That entry is of a different type");
    if (confirm("Delete '" + v.tx.description + "' " + fmt(v.tx.amount, v.tx.currency) + " on " + v.tx.date + "?")) {
        app_.transactions().remove(uid(), id);
        std::cout << "  Deleted. The account balance was adjusted.\n";
    }
}

TransactionFilter Menu::promptFilter(std::vector<TransactionType> types) {
    TransactionFilter f;
    f.types = std::move(types);
    std::cout << "  Leave a field empty to skip it.\n";
    const std::string kw = ask("Keyword (description/amount/account/category): ");
    if (!kw.empty()) f.keyword = kw;
    std::string d = ask("From date (YYYY-MM-DD): ");
    if (!d.empty()) { ValidationService::date("From date", d); f.dateFrom = d; }
    d = ask("To date (YYYY-MM-DD): ");
    if (!d.empty()) { ValidationService::date("To date", d); f.dateTo = d; }
    if (f.dateFrom && f.dateTo && *f.dateFrom > *f.dateTo) throw ValidationError("From date is after To date");
    std::string s = ask("Account ID: ");
    if (!s.empty()) f.accountId = std::stoll(s);
    s = ask("Category ID: ");
    if (!s.empty()) f.categoryId = std::stoll(s);
    s = ask("Min amount: ");
    if (!s.empty()) { auto v = money::parse(s); if (!v) throw ValidationError("Invalid min amount"); f.minAmount = *v; }
    s = ask("Max amount: ");
    if (!s.empty()) { auto v = money::parse(s); if (!v) throw ValidationError("Invalid max amount"); f.maxAmount = *v; }
    s = ask("Payment method name (e.g. UPI): ");
    if (!s.empty()) f.paymentMethod = s;
    if (f.types.empty()) {
        std::cout << "  Type: 1 Income  2 Expense  3 Transfers  (Enter = all)\n";
        s = ask("Type: ");
        if (s == "1") f.types = {TransactionType::Income};
        else if (s == "2") f.types = {TransactionType::Expense};
        else if (s == "3") f.types = {TransactionType::TransferIn, TransactionType::TransferOut};
    }
    std::cout << "  Sort: 1 Latest first  2 Oldest first  3 Highest amount  4 Lowest amount\n";
    switch (askInt("Sort [1]: ", 1, 4)) {
        case 2: f.sort = SortOrder::OldestFirst; break;
        case 3: f.sort = SortOrder::HighestAmount; break;
        case 4: f.sort = SortOrder::LowestAmount; break;
        default: f.sort = SortOrder::LatestFirst;
    }
    return f;
}

void Menu::listTransactions(const TransactionFilter& f) { printTransactions(app_.transactions().search(uid(), f)); }

void Menu::printTransactions(const std::vector<TransactionView>& v) {
    if (v.empty()) {
        std::cout << "  No transactions found.\n";
        return;
    }
    std::vector<std::vector<std::string>> rows;
    for (const auto& t : v) {
        const bool plus = increasesBalance(t.tx.type);
        rows.push_back({std::to_string(t.tx.id), t.tx.date, typeLabel(t.tx.type), clip(t.accountName, 16),
                        t.categoryName.empty() ? "-" : clip(t.categoryName, 16),
                        (plus ? "+" : "-") + fmt(t.tx.amount, t.tx.currency), clip(t.tx.description, 24)});
    }
    table({"ID", "Date", "Type", "Account", "Category", "Amount", "Description"}, rows, {true, false, false, false, false, true, false});
    std::cout << "  " << v.size() << " record(s).\n";
}

// ============================ transfers ============================

void Menu::transferMenu() {
    for (;;) {
        const int c = choose("TRANSFER MANAGEMENT", {"Transfer Money", "View Transfer History", "Search Transfers", "Reverse (Undo) a Transfer"}, "Back");
        if (c == 0) return;
        guarded([&] {
            if (c == 1) doTransfer();
            else if (c == 2) printTransfers(app_.transfers().search(uid(), {}));
            else if (c == 3) {
                TransferFilter f;
                const std::string kw = ask("Keyword (description/account/amount): ");
                if (!kw.empty()) f.keyword = kw;
                std::string s = ask("Account ID (either side): ");
                if (!s.empty()) f.accountId = std::stoll(s);
                s = ask("From date: ");
                if (!s.empty()) { ValidationService::date("From date", s); f.dateFrom = s; }
                s = ask("To date: ");
                if (!s.empty()) { ValidationService::date("To date", s); f.dateTo = s; }
                printTransfers(app_.transfers().search(uid(), f));
            } else {
                printTransfers(app_.transfers().search(uid(), {}));
                const int64_t id = askId("Transfer ID to reverse: ");
                if (confirm("Reverse this transfer?")) {
                    app_.transfers().reverse(uid(), id);
                    std::cout << "  Transfer reversed.\n";
                }
            }
        });
        pause();
    }
}

void Menu::doTransfer() {
    banner("TRANSFER MONEY");
    const auto accts = app_.accounts().list(uid(), false);
    if (accts.size() < 2) throw BusinessRuleError("You need at least two active accounts to transfer between.");
    showAccounts(accts);
    TransferRequest r;
    r.sourceAccountId = askId("From account ID: ");
    r.destinationAccountId = askId("To account ID: ");
    const Account src = app_.accounts().get(uid(), r.sourceAccountId);
    const Account dst = app_.accounts().get(uid(), r.destinationAccountId);
    r.amount = askMoney("Amount (" + src.currency + "): ");
    if (src.currency != dst.currency) {
        std::string hint;
        if (auto stored = app_.currency().rateMicro(src.currency, dst.currency)) hint = " (stored: " + money::formatRate(*stored) + ")";
        const auto rate = money::parseRateMicro(ask("Exchange rate, 1 " + src.currency + " = ? " + dst.currency + hint + ": "));
        if (!rate) throw ValidationError("An explicit, valid exchange rate is required");
        r.exchangeRateMicro = rate;
        std::cout << "  " << dst.name << " will receive " << fmt(money::convert(r.amount, *rate), dst.currency) << ".\n";
    }
    r.date = askDate("Date");
    r.description = ask("Description (optional): ");
    if (!confirm("Transfer " + fmt(r.amount, src.currency) + " from " + src.name + " to " + dst.name + "?")) return;
    app_.transfers().transfer(uid(), r);
    const Account s2 = app_.accounts().get(uid(), src.id), d2 = app_.accounts().get(uid(), dst.id);
    std::cout << "  Done. " << s2.name << ": " << fmt(s2.balance, s2.currency) << " | " << d2.name << ": " << fmt(d2.balance, d2.currency) << "\n";
}

void Menu::printTransfers(const std::vector<TransferView>& v) {
    if (v.empty()) {
        std::cout << "  No transfers found.\n";
        return;
    }
    std::vector<std::vector<std::string>> rows;
    for (const auto& t : v) {
        const auto& x = t.transfer;
        std::string rec = fmt(x.destinationAmount, x.destinationCurrency);
        if (x.sourceCurrency != x.destinationCurrency) rec += " @" + money::formatRate(x.exchangeRateMicro);
        rows.push_back({std::to_string(x.id), x.date, clip(t.sourceName, 16), clip(t.destinationName, 16), fmt(x.sourceAmount, x.sourceCurrency), rec, clip(x.description, 20)});
    }
    table({"ID", "Date", "From", "To", "Sent", "Received", "Note"}, rows, {true, false, false, false, true, true, false});
}

// ============================ history / search / categories ============================

void Menu::historyMenu() {
    banner("TRANSACTION HISTORY (all types, latest first)");
    TransactionFilter f;
    f.limit = 100;
    listTransactions(f);
    std::cout << "  (Showing up to 100. Use Search and Filter for more.)\n";
    pause();
}

void Menu::searchMenu() {
    banner("SEARCH AND FILTER");
    listTransactions(promptFilter({}));
    pause();
}

void Menu::categoryMenu() {
    for (;;) {
        const int c = choose("CATEGORY MANAGEMENT", {"Create Category", "Edit Category", "View Categories", "Delete Category"}, "Back");
        if (c == 0) return;
        guarded([&] {
            auto show = [&] {
                std::vector<std::vector<std::string>> rows;
                for (const auto& k : app_.categories().list(uid()))
                    rows.push_back({std::to_string(k.id), k.name, k.type == CategoryType::Income ? "Income" : "Expense",
                                    std::to_string(app_.categories().usageCount(uid(), k.id)), clip(k.description, 30)});
                table({"ID", "Name", "Type", "Used", "Description"}, rows, {true, false, false, true, false});
            };
            if (c == 1) {
                const std::string name = ask("Name: ");
                const int64_t t = askInt("Type (1 = Income, 2 = Expense): ", 1, 2);
                app_.categories().create(uid(), name, t == 1 ? CategoryType::Income : CategoryType::Expense, ask("Description (optional): "));
                std::cout << "  Category created.\n";
            } else if (c == 2) {
                show();
                const Category k = app_.categories().get(uid(), askId("Category ID: "));
                app_.categories().update(uid(), k.id, askDefault("Name", k.name), askDefault("Description", k.description));
                std::cout << "  Category updated.\n";
            } else if (c == 3) {
                show();
            } else {
                show();
                const Category k = app_.categories().get(uid(), askId("Category ID to delete: "));
                std::optional<int64_t> reassign;
                const int64_t used = app_.categories().usageCount(uid(), k.id);
                if (used > 0) {
                    std::cout << "  '" << k.name << "' is used by " << used << " transaction(s); they must be reassigned.\n";
                    reassign = askId("Reassign them to category ID: ");
                }
                if (confirm("Delete category '" + k.name + "'?")) {
                    app_.categories().remove(uid(), k.id, reassign);
                    std::cout << "  Category deleted.\n";
                }
            }
        });
        pause();
    }
}

// ============================ budgets ============================

void Menu::showBudgets(int month, int year) {
    const auto list = app_.budgets().list(uid(), month, year);
    if (list.empty()) {
        std::cout << "  No budgets for " << year << "-" << std::setfill('0') << std::setw(2) << month << std::setfill(' ') << ".\n";
        return;
    }
    std::vector<std::vector<std::string>> rows;
    for (const auto& b : list)
        rows.push_back({std::to_string(b.budget.id), clip(b.label(), 26), fmt(b.budget.amount, b.budget.currency), fmt(b.spent, b.budget.currency),
                        fmt(b.remaining, b.budget.currency), bar(b.percent) + " " + std::to_string(b.percent) + "%", b.message()});
    table({"ID", "Scope", "Budget", "Spent", "Remaining", "Utilization", "Status"}, rows, {true, false, true, true, true, false, false});
    for (const auto& b : list)
        if (b.ratesMissing) std::cout << "  ! '" << b.label() << "': some spending in another currency is excluded (no exchange rate).\n";
}

void Menu::budgetMenu() {
    for (;;) {
        const int c = choose("BUDGET MANAGEMENT",
                             {"Set Monthly Budget (overall)", "Set Category Budget", "View Budgets", "Update Budget", "View Budget Utilization", "Delete Budget"},
                             "Back");
        if (c == 0) return;
        guarded([&] {
            const int dm = date::currentMonth(), dy = date::currentYear();
            auto period = [&](int& m, int& y) {
                const std::string ms = ask("Month 1-12 (Enter = " + std::to_string(dm) + "): ");
                m = ms.empty() ? dm : static_cast<int>(std::stol(ms));
                const std::string ys = ask("Year (Enter = " + std::to_string(dy) + "): ");
                y = ys.empty() ? dy : static_cast<int>(std::stol(ys));
                ValidationService::monthYear(m, y);
            };
            if (c == 1 || c == 2) {
                BudgetInput in;
                period(in.month, in.year);
                if (c == 2) {
                    for (const auto& k : app_.categories().list(uid(), CategoryType::Expense)) std::cout << "  " << std::setw(4) << k.id << "  " << k.name << "\n";
                    in.categoryId = askId("Expense category ID: ");
                }
                const std::string a = ask("Limit to one account? Account ID (Enter = all accounts): ");
                if (!a.empty()) in.accountId = std::stoll(a);
                else in.currency = reportingCurrency_;
                in.amount = askMoney("Budget amount: ");
                const BudgetSetResult r = app_.budgets().set(uid(), in);
                std::cout << "  Budget " << (r.created ? "created" : "updated") << " (ID " << r.budgetId << ").\n";
                for (const auto& w : r.warnings) std::cout << "  ! " << w << "\n";
            } else if (c == 3 || c == 5) {
                int m, y;
                period(m, y);
                showBudgets(m, y);
            } else if (c == 4) {
                int m, y;
                period(m, y);
                showBudgets(m, y);
                const int64_t id = askId("Budget ID to update: ");
                app_.budgets().updateAmount(uid(), id, askMoney("New amount: "));
                std::cout << "  Budget updated.\n";
            } else {
                int m, y;
                period(m, y);
                showBudgets(m, y);
                const int64_t id = askId("Budget ID to delete: ");
                if (confirm("Delete this budget?")) {
                    app_.budgets().remove(uid(), id);
                    std::cout << "  Budget deleted.\n";
                }
            }
        });
        pause();
    }
}

// ============================ reports ============================

std::pair<std::string, std::string> Menu::askRange() {
    const int y = date::currentYear(), m = date::currentMonth();
    const std::string def1 = date::monthStart(y, m), def2 = date::today();
    std::string from = ask("From date (Enter = " + def1 + "): "), to = ask("To date (Enter = " + def2 + "): ");
    if (from.empty()) from = def1;
    if (to.empty()) to = def2;
    ValidationService::dateRange(from, to);
    return {from, to};
}

void Menu::printReport(const Report& r, bool showShare) {
    std::cout << "\n " << r.title << "  [" << r.currency << "]\n";
    if (r.rows.empty()) std::cout << "  (no data)\n";
    std::vector<std::vector<std::string>> rows;
    for (const auto& row : r.rows) {
        std::vector<std::string> cells = {row.label, fmt(row.amount, r.currency)};
        if (showShare) cells.push_back(std::to_string(row.share / 10) + "." + std::to_string(row.share % 10) + "%");
        rows.push_back(cells);
    }
    if (!r.rows.empty()) {
        if (showShare) table({"Item", "Amount", "Share"}, rows, {false, true, true});
        else table({"Item", "Amount"}, rows, {false, true});
        std::cout << "  Total: " << fmt(r.total, r.currency) << "\n";
    }
    for (const auto& w : r.warnings) std::cout << "  ! " << w << "\n";
}

void Menu::incomeExpensePeriodReport(TransactionType type) {
    const int g = static_cast<int>(askInt("Granularity: 1 Daily  2 Weekly  3 Monthly  4 Yearly: ", 1, 4));
    const auto [from, to] = askRange();
    const Granularity gr[] = {Granularity::Daily, Granularity::Weekly, Granularity::Monthly, Granularity::Yearly};
    printReport(app_.reports().periodTotals(uid(), type, gr[g - 1], from, to, reportingCurrency_));
}

void Menu::reportsMenu() {
    for (;;) {
        const int c = choose("REPORTS AND ANALYTICS  (" + reportingCurrency_ + ")",
                             {"Income report (daily/weekly/monthly/yearly)", "Expense report (daily/weekly/monthly/yearly)", "Income by account",
                              "Income by category", "Expenses by account", "Expenses by category", "Account statement", "Account balance history",
                              "Account-wise income and expenses", "Income vs expenses", "Monthly savings (year)", "Annual financial summary",
                              "Total financial position", "Category spending analysis", "Budget utilization report"},
                             "Back");
        if (c == 0) return;
        guarded([&] {
            auto accountPick = [&] {
                showAccounts(app_.accounts().list(uid()));
                return askId("Account ID: ");
            };
            auto yearAsk = [&] {
                const std::string s = ask("Year (Enter = " + std::to_string(date::currentYear()) + "): ");
                return s.empty() ? date::currentYear() : static_cast<int>(std::stol(s));
            };
            switch (c) {
                case 1: incomeExpensePeriodReport(TransactionType::Income); break;
                case 2: incomeExpensePeriodReport(TransactionType::Expense); break;
                case 3: { auto [f, t] = askRange(); printReport(app_.reports().byAccount(uid(), TransactionType::Income, f, t, reportingCurrency_)); break; }
                case 4: { auto [f, t] = askRange(); printReport(app_.reports().byCategory(uid(), TransactionType::Income, f, t, reportingCurrency_), true); break; }
                case 5: { auto [f, t] = askRange(); printReport(app_.reports().byAccount(uid(), TransactionType::Expense, f, t, reportingCurrency_)); break; }
                case 6: { auto [f, t] = askRange(); printReport(app_.reports().byCategory(uid(), TransactionType::Expense, f, t, reportingCurrency_), true); break; }
                case 7: {
                    const int64_t id = accountPick();
                    auto [f, t] = askRange();
                    const AccountStatement s = app_.reports().accountStatement(uid(), id, f, t);
                    const std::string cur = s.account.currency;
                    std::cout << "\n STATEMENT: " << s.account.name << " (" << f << " to " << t << ")\n Opening balance: " << fmt(s.openingBalance, cur) << "\n";
                    std::vector<std::vector<std::string>> rows;
                    for (const auto& l : s.lines)
                        rows.push_back({l.date, l.type, clip(l.category.empty() ? l.description : l.category + ": " + l.description, 30), fmt(l.amount, cur), fmt(l.balance, cur)});
                    if (!rows.empty()) table({"Date", "Type", "Details", "Amount", "Balance"}, rows, {false, false, false, true, true});
                    std::cout << " Money in: " << fmt(s.totalIn, cur) << "  Money out: " << fmt(s.totalOut, cur) << "\n Closing balance: " << fmt(s.closingBalance, cur) << "\n";
                    break;
                }
                case 8: { const int64_t id = accountPick(); auto [f, t] = askRange(); printReport(app_.reports().accountBalanceHistory(uid(), id, f, t)); break; }
                case 9: {
                    auto [f, t] = askRange();
                    std::vector<std::vector<std::string>> rows;
                    for (const auto& r : app_.reports().accountIncomeExpense(uid(), f, t))
                        rows.push_back({r.account, r.currency, fmt(r.income, r.currency), fmt(r.expense, r.currency), fmt(r.transfersIn - r.transfersOut, r.currency)});
                    table({"Account", "Cur", "Income", "Expenses", "Net transfers"}, rows, {false, false, true, true, true});
                    std::cout << "  (Amounts are in each account's own currency. Transfers are shown separately and are not income/expense.)\n";
                    break;
                }
                case 10: {
                    auto [f, t] = askRange();
                    const IncomeVsExpense x = app_.reports().incomeVsExpense(uid(), f, t, reportingCurrency_);
                    std::cout << "\n Income:   " << fmt(x.income, x.currency) << "\n Expenses: " << fmt(x.expense, x.currency) << "\n Savings:  " << fmt(x.savings, x.currency) << "\n";
                    for (const auto& w : x.warnings) std::cout << "  ! " << w << "\n";
                    break;
                }
                case 11: printReport(app_.reports().monthlySavings(uid(), yearAsk(), reportingCurrency_)); break;
                case 12: {
                    const AnnualSummary a = app_.reports().annualSummary(uid(), yearAsk(), reportingCurrency_);
                    std::cout << "\n ANNUAL SUMMARY " << a.year << "\n Income: " << fmt(a.totals.income, a.totals.currency) << "  Expenses: " << fmt(a.totals.expense, a.totals.currency)
                              << "  Savings: " << fmt(a.totals.savings, a.totals.currency) << "\n";
                    Report m;
                    m.title = "Savings by month";
                    m.currency = a.totals.currency;
                    m.rows = a.monthlySavings;
                    printReport(m);
                    printReport(a.incomeByCategory, true);
                    printReport(a.topExpenseCategories, true);
                    break;
                }
                case 13: {
                    const Consolidated p = app_.reports().totalFinancialPosition(uid(), reportingCurrency_);
                    std::cout << "\n Net position:  " << fmt(p.total, p.currency) << "\n Assets:        " << fmt(p.assets, p.currency) << "\n Amount owed:   " << fmt(p.liabilities, p.currency) << "\n";
                    for (const auto& u : p.unconverted) std::cout << "  ! " << u << " excluded (no exchange rate)\n";
                    break;
                }
                case 14: { auto [f, t] = askRange(); printReport(app_.reports().categorySpendingAnalysis(uid(), f, t, reportingCurrency_), true); break; }
                case 15: {
                    const std::string ms = ask("Month 1-12 (Enter = current): "), ys = ask("Year (Enter = current): ");
                    const int m = ms.empty() ? date::currentMonth() : static_cast<int>(std::stol(ms));
                    const int y = ys.empty() ? date::currentYear() : static_cast<int>(std::stol(ys));
                    ValidationService::monthYear(m, y);
                    showBudgets(m, y);
                    break;
                }
            }
        });
        pause();
    }
}

// ============================ profile ============================

void Menu::profileMenu() {
    for (;;) {
        const int c = choose("USER PROFILE", {"View Account Information", "Update Profile", "Change Password"}, "Back");
        if (c == 0) return;
        guarded([&] {
            User u = app_.users().getById(uid());
            if (c == 1) {
                std::cout << " Name:       " << u.fullName << "\n Username:   " << u.username << "\n Email:      " << u.email << "\n Registered: " << u.createdAt << " (UTC)\n";
            } else if (c == 2) {
                u = app_.users().updateProfile(u.id, askDefault("Full name", u.fullName), askDefault("Email", u.email));
                app_.session().refreshUser(u);
                std::cout << "  Profile updated.\n";
            } else {
                const std::string oldPw = askPassword("Current password: ");
                const std::string np = askPassword("New password: ");
                if (np != askPassword("Confirm new password: ")) throw ValidationError("Passwords do not match");
                app_.users().changePassword(u.id, oldPw, np);
                std::cout << "  Password changed.\n";
            }
        });
        pause();
    }
}

}  // namespace et
