#include "test_fixture.h"
using namespace et;

TEST(income_increases_balance_and_expense_decreases) {
    Fixture f;
    int64_t a = f.account("Bank", AccountType::Bank, 100000);
    f.income(a, 250000);
    CHECK_EQ(f.bal(a), 350000);
    f.expense(a, 120000);
    CHECK_EQ(f.bal(a), 230000);
}

TEST(income_edit_reverses_and_reapplies) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 0);
    int64_t b = f.account("B", AccountType::Bank, 0);
    int64_t id = f.income(a, 100000);
    TransactionInput in; in.type = TransactionType::Income; in.accountId = a; in.amount = 70000; in.date = "2026-03-12";
    in.categoryId = f.category("Business", CategoryType::Income); in.description = "edited";
    f.app->transactions().edit(f.uid, id, in);
    CHECK_EQ(f.bal(a), 70000);
    in.accountId = b;                                       // move to another account
    f.app->transactions().edit(f.uid, id, in);
    CHECK_EQ(f.bal(a), 0);
    CHECK_EQ(f.bal(b), 70000);
    CHECK_EQ(f.app->transactions().get(f.uid, id).categoryName, std::string("Business"));
}

TEST(income_delete_restores_balance) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 5000);
    int64_t id = f.income(a, 100000);
    f.app->transactions().remove(f.uid, id);
    CHECK_EQ(f.bal(a), 5000);
    CHECK_THROWS(f.app->transactions().get(f.uid, id), NotFoundError);
}

TEST(expense_edit_and_delete_balance_effects) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Cash, 100000);
    int64_t id = f.expense(a, 30000);
    TransactionInput in; in.type = TransactionType::Expense; in.accountId = a; in.amount = 45000; in.date = "2026-03-11";
    in.categoryId = f.category("Rent", CategoryType::Expense);
    f.app->transactions().edit(f.uid, id, in);
    CHECK_EQ(f.bal(a), 55000);
    f.app->transactions().remove(f.uid, id);
    CHECK_EQ(f.bal(a), 100000);
}

TEST(edit_that_would_overdraw_is_rejected_atomically) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Cash, 0);
    int64_t inc = f.income(a, 10000);
    f.expense(a, 9000);
    CHECK_THROWS(f.app->transactions().remove(f.uid, inc), BusinessRuleError);   // would leave -90.00
    CHECK_EQ(f.bal(a), 1000);
    TransactionInput in; in.type = TransactionType::Income; in.accountId = a; in.amount = 500; in.date = "2026-03-10";
    in.categoryId = f.category("Salary", CategoryType::Income);
    CHECK_THROWS(f.app->transactions().edit(f.uid, inc, in), BusinessRuleError);
    CHECK_EQ(f.bal(a), 1000);
    CHECK_EQ(f.app->transactions().get(f.uid, inc).tx.amount, 10000);
}

TEST(transaction_validation) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Cash, 100000);
    CHECK_THROWS(f.expense(a, 0), ValidationError);
    CHECK_THROWS(f.expense(a, -5), ValidationError);
    CHECK_THROWS(f.expense(a, 100, "2026-02-30"), ValidationError);
    CHECK_THROWS(f.expense(a, 100, "03/11/2026"), ValidationError);
    CHECK_THROWS(f.expense(a, 100, "2026-03-11", "Salary"), NotFoundError);       // income category id 0 => not found
    TransactionInput in; in.accountId = a; in.type = TransactionType::Expense; in.amount = 100; in.date = "2026-03-11";
    in.categoryId = f.category("Salary", CategoryType::Income);                   // wrong category type
    CHECK_THROWS(f.app->transactions().add(f.uid, in), ValidationError);
    in.categoryId = f.category("Food", CategoryType::Expense);
    in.paymentMethod = "Barter";
    CHECK_THROWS(f.app->transactions().add(f.uid, in), ValidationError);
    in.paymentMethod = "UPI";
    in.accountId = 9999;
    CHECK_THROWS(f.app->transactions().add(f.uid, in), NotFoundError);
    CHECK_EQ(f.bal(a), 100000);
}

TEST(transaction_search_filter_sort) {
    Fixture f;
    int64_t a = f.account("Wallet", AccountType::DigitalWallet, 1000000);
    int64_t b = f.account("Bank", AccountType::Bank, 1000000);
    f.expense(a, 500, "2026-01-05", "Food");
    f.expense(a, 9000, "2026-02-10", "Rent");
    f.expense(b, 2500, "2026-02-20", "Food");
    f.income(b, 70000, "2026-02-25");
    TransactionFilter t;
    t.types = {TransactionType::Expense};
    CHECK_EQ(f.app->transactions().search(f.uid, t).size(), 3u);
    t.accountId = a;
    CHECK_EQ(f.app->transactions().search(f.uid, t).size(), 2u);
    t.accountId.reset(); t.dateFrom = "2026-02-01"; t.dateTo = "2026-02-28";
    CHECK_EQ(f.app->transactions().search(f.uid, t).size(), 2u);
    t.sort = SortOrder::HighestAmount;
    CHECK_EQ(f.app->transactions().search(f.uid, t).front().tx.amount, 9000);
    t.sort = SortOrder::LowestAmount;
    CHECK_EQ(f.app->transactions().search(f.uid, t).front().tx.amount, 2500);
    TransactionFilter k; k.keyword = "rent";                                      // category name
    CHECK_EQ(f.app->transactions().search(f.uid, k).size(), 1u);
    k.keyword = "25.00";                                                           // amount 25.00
    CHECK_EQ(f.app->transactions().search(f.uid, k).size(), 1u);
    k.keyword = "wallet";                                                          // account name
    CHECK_EQ(f.app->transactions().search(f.uid, k).size(), 2u);
    TransactionFilter lim; lim.limit = 2; lim.sort = SortOrder::OldestFirst;
    auto r = f.app->transactions().search(f.uid, lim);
    CHECK_EQ(r.size(), 2u);
    CHECK_EQ(r.front().tx.date, std::string("2026-01-05"));
}

TEST(category_management_rules) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Cash, 100000);
    int64_t custom = f.app->categories().create(f.uid, "Pets", CategoryType::Expense, "pet stuff");
    CHECK_THROWS(f.app->categories().create(f.uid, "pets", CategoryType::Expense), ValidationError);
    f.app->categories().create(f.uid, "Pets", CategoryType::Income);              // same name, other type: allowed
    TransactionInput in; in.accountId = a; in.type = TransactionType::Expense; in.amount = 100; in.date = "2026-03-01"; in.categoryId = custom;
    int64_t tx = f.app->transactions().add(f.uid, in);
    CHECK_THROWS(f.app->categories().remove(f.uid, custom), BusinessRuleError);   // in use
    CHECK_THROWS(f.app->categories().remove(f.uid, custom, f.category("Salary", CategoryType::Income)), ValidationError);  // wrong type
    f.app->categories().remove(f.uid, custom, f.category("Other", CategoryType::Expense));
    CHECK_EQ(f.app->transactions().get(f.uid, tx).categoryName, std::string("Other"));
    int64_t unused = f.app->categories().create(f.uid, "Unused", CategoryType::Expense);
    f.app->categories().remove(f.uid, unused);
    CHECK_THROWS(f.app->categories().get(f.uid, unused), NotFoundError);
}
