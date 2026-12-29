#include "test_fixture.h"
using namespace et;

static BudgetInput bud(std::optional<int64_t> cat, int64_t amt, std::optional<int64_t> acct = std::nullopt) {
    BudgetInput b; b.categoryId = cat; b.accountId = acct; b.amount = amt; b.month = 3; b.year = 2026; return b;
}

TEST(budget_levels) {
    CHECK(BudgetManager::levelFor(0, 1000) == BudgetLevel::Normal);
    CHECK(BudgetManager::levelFor(499, 1000) == BudgetLevel::Normal);
    CHECK(BudgetManager::levelFor(500, 1000) == BudgetLevel::Halfway);
    CHECK(BudgetManager::levelFor(799, 1000) == BudgetLevel::Halfway);
    CHECK(BudgetManager::levelFor(800, 1000) == BudgetLevel::Warning);
    CHECK(BudgetManager::levelFor(999, 1000) == BudgetLevel::Warning);
    CHECK(BudgetManager::levelFor(1000, 1000) == BudgetLevel::Reached);
    CHECK(BudgetManager::levelFor(1001, 1000) == BudgetLevel::Exceeded);
}

TEST(budget_utilization_and_exceeded) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 10000000);
    int64_t food = f.category("Food", CategoryType::Expense);
    auto r = f.app->budgets().set(f.uid, bud(food, 100000));
    CHECK(r.created);
    f.expense(a, 40000, "2026-03-05", "Food");
    auto s = f.app->budgets().status(f.uid, r.budgetId);
    CHECK_EQ(s.spent, 40000);
    CHECK_EQ(s.remaining, 60000);
    CHECK_EQ(s.percent, 40);
    f.expense(a, 45000, "2026-03-06", "Food");
    s = f.app->budgets().status(f.uid, r.budgetId);
    CHECK(s.level == BudgetLevel::Warning);                       // 85%
    f.expense(a, 20000, "2026-03-07", "Food");
    s = f.app->budgets().status(f.uid, r.budgetId);
    CHECK(s.level == BudgetLevel::Exceeded);
    CHECK_EQ(s.remaining, -5000);
    f.expense(a, 99999, "2026-04-01", "Food");                    // other month: ignored
    f.expense(a, 99999, "2026-03-08", "Rent");                    // other category: ignored
    CHECK_EQ(f.app->budgets().status(f.uid, r.budgetId).spent, 105000);
}

TEST(budget_ignores_transfers_and_income) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 1000000);
    int64_t b = f.account("B", AccountType::Bank, 0);
    auto r = f.app->budgets().set(f.uid, bud(std::nullopt, 100000));       // overall
    TransferRequest t; t.sourceAccountId = a; t.destinationAccountId = b; t.amount = 500000; t.date = "2026-03-10";
    f.app->transfers().transfer(f.uid, t);
    f.income(a, 300000, "2026-03-11");
    CHECK_EQ(f.app->budgets().status(f.uid, r.budgetId).spent, 0);
    f.expense(a, 25000, "2026-03-12");
    CHECK_EQ(f.app->budgets().status(f.uid, r.budgetId).spent, 25000);
}

TEST(budget_overlap_not_double_counted_and_warned) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 10000000);
    int64_t overall = f.app->budgets().set(f.uid, bud(std::nullopt, 100000)).budgetId;
    int64_t food = f.app->budgets().set(f.uid, bud(f.category("Food", CategoryType::Expense), 70000)).budgetId;
    auto r = f.app->budgets().set(f.uid, bud(f.category("Rent", CategoryType::Expense), 70000));
    CHECK_EQ(r.warnings.size(), 1u);                              // 140k of category budgets vs 100k overall
    f.expense(a, 30000, "2026-03-05", "Food");
    CHECK_EQ(f.app->budgets().status(f.uid, overall).spent, 30000);   // counted once in each budget, not summed
    CHECK_EQ(f.app->budgets().status(f.uid, food).spent, 30000);
}

TEST(budget_upsert_update_remove_and_validation) {
    Fixture f;
    int64_t food = f.category("Food", CategoryType::Expense);
    auto r1 = f.app->budgets().set(f.uid, bud(food, 50000));
    auto r2 = f.app->budgets().set(f.uid, bud(food, 60000));
    CHECK_EQ(r1.budgetId, r2.budgetId);
    CHECK(!r2.created);
    f.app->budgets().updateAmount(f.uid, r1.budgetId, 75000);
    CHECK_EQ(f.app->budgets().status(f.uid, r1.budgetId).budget.amount, 75000);
    CHECK_THROWS(f.app->budgets().set(f.uid, bud(food, 0)), ValidationError);
    BudgetInput bad = bud(food, 100); bad.month = 13;
    CHECK_THROWS(f.app->budgets().set(f.uid, bad), ValidationError);
    CHECK_THROWS(f.app->budgets().set(f.uid, bud(f.category("Salary", CategoryType::Income), 100)), ValidationError);
    f.app->budgets().remove(f.uid, r1.budgetId);
    CHECK_THROWS(f.app->budgets().status(f.uid, r1.budgetId), NotFoundError);
}

TEST(budget_account_specific_and_alerts) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 10000000);
    int64_t b = f.account("B", AccountType::Bank, 10000000);
    auto r = f.app->budgets().set(f.uid, bud(std::nullopt, 10000, a));
    f.expense(b, 9000, "2026-03-05");                              // other account: not counted
    CHECK_EQ(f.app->budgets().status(f.uid, r.budgetId).spent, 0);
    f.expense(a, 8500, "2026-03-06");
    auto alerts = f.app->budgets().alertsFor(f.uid, a, f.category("Food", CategoryType::Expense), "2026-03-06");
    CHECK_EQ(alerts.size(), 1u);
    CHECK(alerts[0].level == BudgetLevel::Warning);
    CHECK_EQ(f.app->budgets().alertsFor(f.uid, b, f.category("Food", CategoryType::Expense), "2026-03-06").size(), 0u);
}
