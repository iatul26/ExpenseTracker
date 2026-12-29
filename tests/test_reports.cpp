#include <cstdio>

#include "test_fixture.h"
using namespace et;

static void seed(Fixture& f, int64_t& cash, int64_t& bank) {
    cash = f.account("Cash", AccountType::Cash, 100000);
    bank = f.account("Bank", AccountType::Bank, 500000);
    f.income(bank, 300000, "2026-03-01", "Salary");
    f.income(bank, 50000, "2026-03-15", "Gifts");
    f.income(bank, 200000, "2026-04-01", "Salary");
    f.expense(cash, 20000, "2026-03-02", "Food");
    f.expense(cash, 10000, "2026-03-02", "Food");
    f.expense(bank, 80000, "2026-03-20", "Rent");
    f.expense(bank, 5000, "2026-04-02", "Food");
    TransferRequest t; t.sourceAccountId = bank; t.destinationAccountId = cash; t.amount = 150000; t.date = "2026-03-25";
    f.app->transfers().transfer(f.uid, t);                         // must not appear in any income/expense figure
}

TEST(report_period_totals_daily_monthly_yearly) {
    Fixture f; int64_t cash, bank; seed(f, cash, bank);
    auto& r = f.app->reports();
    Report daily = r.periodTotals(f.uid, TransactionType::Expense, Granularity::Daily, "2026-03-01", "2026-03-31", "INR");
    CHECK_EQ(daily.rows.size(), 2u);                                // 03-02 and 03-20
    CHECK_EQ(daily.rows[0].amount, 30000);
    CHECK_EQ(daily.total, 110000);
    Report monthly = r.periodTotals(f.uid, TransactionType::Income, Granularity::Monthly, "2026-01-01", "2026-12-31", "INR");
    CHECK_EQ(monthly.rows.size(), 2u);
    CHECK_EQ(monthly.rows[0].amount, 350000);
    CHECK_EQ(monthly.rows[1].amount, 200000);
    Report yearly = r.periodTotals(f.uid, TransactionType::Income, Granularity::Yearly, "2026-01-01", "2026-12-31", "INR");
    CHECK_EQ(yearly.total, 550000);
    Report weekly = r.periodTotals(f.uid, TransactionType::Expense, Granularity::Weekly, "2026-03-01", "2026-03-31", "INR");
    CHECK_EQ(weekly.total, 110000);
    CHECK(weekly.rows.size() >= 2);
}

TEST(report_transfers_excluded_from_income_and_expense) {
    Fixture f; int64_t cash, bank; seed(f, cash, bank);
    auto x = f.app->reports().incomeVsExpense(f.uid, "2026-03-01", "2026-03-31", "INR");
    CHECK_EQ(x.income, 350000);
    CHECK_EQ(x.expense, 110000);
    CHECK_EQ(x.savings, 240000);
    Report byAcc = f.app->reports().byAccount(f.uid, TransactionType::Income, "2026-03-01", "2026-03-31", "INR");
    CHECK_EQ(byAcc.total, 350000);
    CHECK_EQ(byAcc.rows.size(), 1u);                                // cash received a transfer but earned no income
    auto d = f.app->reports().dashboard(f.uid, "INR");
    CHECK_EQ(d.totalIncome, 550000);
    CHECK_EQ(d.totalExpenses, 115000);
}

TEST(report_by_category_shares) {
    Fixture f; int64_t cash, bank; seed(f, cash, bank);
    Report c = f.app->reports().byCategory(f.uid, TransactionType::Expense, "2026-01-01", "2026-12-31", "INR");
    CHECK_EQ(c.rows.size(), 2u);
    CHECK_EQ(c.rows[0].label, std::string("Rent"));                 // sorted by amount desc
    CHECK_EQ(c.rows[0].amount, 80000);
    CHECK_EQ(c.rows[1].amount, 35000);
    CHECK_EQ(c.rows[0].share, 695);                                 // 80000/115000 = 69.5%
    Report cs = f.app->reports().categorySpendingAnalysis(f.uid, "2026-01-01", "2026-12-31", "INR");
    CHECK_EQ(cs.total, 115000);
}

TEST(report_account_statement_with_running_balance) {
    Fixture f; int64_t cash, bank; seed(f, cash, bank);
    AccountStatement s = f.app->reports().accountStatement(f.uid, cash, "2026-03-01", "2026-03-31");
    CHECK_EQ(s.openingBalance, 100000);
    CHECK_EQ(s.lines.size(), 3u);                                   // 2 expenses + transfer in
    CHECK_EQ(s.lines.back().balance, 100000 - 30000 + 150000);
    CHECK_EQ(s.closingBalance, f.bal(cash));
    AccountStatement later = f.app->reports().accountStatement(f.uid, bank, "2026-04-01", "2026-04-30");
    CHECK_EQ(later.openingBalance, 500000 + 350000 - 80000 - 150000);
    CHECK_EQ(later.closingBalance, f.bal(bank));
    Report h = f.app->reports().accountBalanceHistory(f.uid, bank, "2026-03-01", "2026-04-30");
    CHECK_EQ(h.total, f.bal(bank));
}

TEST(report_account_wise_income_expense_native_currency) {
    Fixture f; int64_t cash, bank; seed(f, cash, bank);
    auto rows = f.app->reports().accountIncomeExpense(f.uid, "2026-03-01", "2026-03-31");
    CHECK_EQ(rows.size(), 2u);
    for (const auto& r : rows) {
        if (r.account == "Cash") { CHECK_EQ(r.income, 0); CHECK_EQ(r.expense, 30000); CHECK_EQ(r.transfersIn, 150000); }
        else { CHECK_EQ(r.income, 350000); CHECK_EQ(r.expense, 80000); CHECK_EQ(r.transfersOut, 150000); }
    }
}

TEST(report_monthly_savings_and_annual_summary) {
    Fixture f; int64_t cash, bank; seed(f, cash, bank);
    Report m = f.app->reports().monthlySavings(f.uid, 2026, "INR");
    CHECK_EQ(m.rows.size(), 12u);
    CHECK_EQ(m.rows[2].amount, 240000);                             // March
    CHECK_EQ(m.rows[3].amount, 195000);                             // April
    AnnualSummary a = f.app->reports().annualSummary(f.uid, 2026, "INR");
    CHECK_EQ(a.totals.income, 550000);
    CHECK_EQ(a.totals.expense, 115000);
    CHECK_EQ(a.totals.savings, 435000);
}

TEST(report_total_position_matches_sum_of_accounts) {
    Fixture f; int64_t cash, bank; seed(f, cash, bank);
    Consolidated c = f.app->reports().totalFinancialPosition(f.uid, "INR");
    CHECK_EQ(c.total, f.bal(cash) + f.bal(bank));
    CHECK_EQ(c.total, 600000 + 550000 - 115000);                    // opening + income - expenses (transfers net to zero)
}

TEST(report_missing_rate_is_flagged_not_mixed) {
    Fixture f;
    f.app->currency().setRate("USD", "INR", 80'000'000);
    int64_t usd = f.account("USD", AccountType::Bank, 100000, 0, "USD");
    f.income(usd, 10000, "2026-03-01");
    CHECK_EQ(f.app->reports().incomeVsExpense(f.uid, "2026-03-01", "2026-03-31", "INR").income, 800000);  // $100 * 80
    f.app->currency().setRate("EUR", "INR", 90'000'000);
    int64_t eur = f.account("EUR", AccountType::Bank, 0, 0, "EUR");
    f.income(eur, 5000, "2026-03-02");
    auto x = f.app->reports().incomeVsExpense(f.uid, "2026-03-01", "2026-03-31", "USD");   // EUR->USD unknown
    CHECK_EQ(x.warnings.size(), 1u);
}

TEST(report_invalid_ranges_rejected) {
    Fixture f;
    CHECK_THROWS(f.app->reports().incomeVsExpense(f.uid, "2026-05-01", "2026-04-01", "INR"), ValidationError);
    CHECK_THROWS(f.app->reports().incomeVsExpense(f.uid, "garbage", "2026-04-01", "INR"), ValidationError);
}

TEST(persistence_survives_close_and_reopen) {
    const std::string path = "et_persist_test.db";
    std::remove(path.c_str()); std::remove((path + "-wal").c_str()); std::remove((path + "-shm").c_str());
    int64_t uid = 0, acct = 0;
    {
        ExpenseTracker app(path, AuthenticationService::Strength::Fast);
        uid = app.users().registerUser("Pat", "pat", "pat@example.com", "Passw0rdOK").id;
        NewAccount a; a.name = "Bank"; a.type = AccountType::Bank; a.openingBalance = 100000;
        acct = app.accounts().create(uid, a);
        TransactionInput in; in.accountId = acct; in.type = TransactionType::Expense; in.amount = 2500; in.date = "2026-03-01";
        for (const auto& c : app.categories().list(uid, CategoryType::Expense)) if (c.name == "Food") in.categoryId = c.id;
        app.transactions().add(uid, in);
    }
    {
        ExpenseTracker app(path, AuthenticationService::Strength::Fast);
        User u = app.users().login("pat", "Passw0rdOK");
        CHECK_EQ(u.id, uid);
        CHECK_EQ(app.accounts().balance(uid, acct), 97500);
        CHECK_EQ(app.transactions().search(uid, {}).size(), 1u);
        CHECK_EQ(app.categories().list(uid).size(), 19u);
    }
    std::remove(path.c_str()); std::remove((path + "-wal").c_str()); std::remove((path + "-shm").c_str());
}
