#include "test_fixture.h"
#include "util/Money.h"
using namespace et;

TEST(account_create_multiple_and_balances) {
    Fixture f;
    int64_t cash = f.account("Cash", AccountType::Cash, 200000);
    int64_t sav = f.account("Savings", AccountType::Savings, 2000000);
    int64_t bank = f.account("Bank", AccountType::Bank, 1500000);
    f.account("Wallet", AccountType::DigitalWallet, 300000);
    CHECK_EQ(f.app->accounts().list(f.uid).size(), 4u);
    CHECK_EQ(f.bal(cash), 200000);
    CHECK_EQ(f.bal(sav), 2000000);
    CHECK_EQ(f.total(), 4000000);                       // 40,000.00 as in the spec example
    f.expense(cash, 50000);                             // only Cash moves
    CHECK_EQ(f.bal(cash), 150000);
    CHECK_EQ(f.bal(bank), 1500000);
    CHECK_EQ(f.total(), 3950000);
}

TEST(account_first_is_default_and_default_switch) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Cash, 0);
    int64_t b = f.account("B", AccountType::Bank, 0);
    CHECK_EQ(f.app->accounts().defaultAccount(f.uid)->id, a);
    f.app->accounts().setDefault(f.uid, b);
    CHECK_EQ(f.app->accounts().defaultAccount(f.uid)->id, b);
    CHECK(!f.app->accounts().get(f.uid, a).isDefault);
}

TEST(account_default_used_when_no_account_given) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Cash, 100000);
    f.account("B", AccountType::Bank, 100000);
    TransactionInput in; in.type = TransactionType::Expense; in.amount = 1000; in.date = "2026-01-05";
    in.categoryId = f.category("Food", CategoryType::Expense);
    f.app->transactions().add(f.uid, in);
    CHECK_EQ(f.bal(a), 99000);
}

TEST(account_update_details) {
    Fixture f;
    int64_t a = f.account("Old", AccountType::Cash, 100);
    f.app->accounts().update(f.uid, a, "New Name", AccountType::Cash, "desc", 0);
    CHECK_EQ(f.app->accounts().get(f.uid, a).name, std::string("New Name"));
    f.account("Other", AccountType::Cash, 0);
    CHECK_THROWS(f.app->accounts().update(f.uid, a, "other", AccountType::Cash, "", 0), ValidationError);  // duplicate, case-insensitive
}

TEST(account_deactivate_blocks_new_transactions_and_keeps_history) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Cash, 100000);
    int64_t b = f.account("B", AccountType::Cash, 100000);
    f.expense(a, 1000);
    f.app->accounts().deactivate(f.uid, a);
    CHECK(!f.app->accounts().get(f.uid, a).isActive);
    CHECK_EQ(f.app->accounts().defaultAccount(f.uid)->id, b);       // default moved to an active account
    CHECK_THROWS(f.expense(a, 100), BusinessRuleError);
    CHECK_THROWS(f.app->accounts().setDefault(f.uid, a), BusinessRuleError);
    CHECK_THROWS(f.app->accounts().remove(f.uid, a), BusinessRuleError);   // has history -> never deletable
    CHECK_EQ(f.app->transactions().search(f.uid, {}).size(), 1u);          // history preserved
    CHECK_EQ(f.total(), 100000);                                           // inactive accounts leave the consolidated view
}

TEST(account_without_history_can_be_deleted) {
    Fixture f;
    int64_t a = f.account("Temp", AccountType::Cash, 0);
    f.app->accounts().remove(f.uid, a);
    CHECK_THROWS(f.app->accounts().get(f.uid, a), NotFoundError);
}

TEST(account_search) {
    Fixture f;
    f.account("HDFC Savings", AccountType::Savings, 0);
    f.account("Cash", AccountType::Cash, 0);
    CHECK_EQ(f.app->accounts().search(f.uid, "hdfc").size(), 1u);
    CHECK_EQ(f.app->accounts().search(f.uid, "%").size(), 0u);  // LIKE wildcards are escaped
}

TEST(account_validation) {
    Fixture f;
    CHECK_THROWS(f.account("", AccountType::Cash, 0), ValidationError);
    CHECK_THROWS(f.account("X", AccountType::Cash, -100), ValidationError);          // negative without overdraft
    CHECK_THROWS(f.account("Card", AccountType::CreditCard, 0, 0), ValidationError);  // card needs a limit
    CHECK_THROWS(f.account("Usd", AccountType::Cash, 0, 0, "USD"), ValidationError);  // no rate stored => unsupported
    f.account("Dup", AccountType::Cash, 0);
    CHECK_THROWS(f.account("dup", AccountType::Cash, 0), ValidationError);
}

TEST(account_insufficient_funds_rejected_and_nothing_changes) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Cash, 10000);
    CHECK_THROWS(f.expense(a, 10001), BusinessRuleError);
    CHECK_EQ(f.bal(a), 10000);
    CHECK_EQ(f.app->transactions().search(f.uid, {}).size(), 0u);
    f.expense(a, 10000);                                  // exactly zero is fine
    CHECK_EQ(f.bal(a), 0);
}

TEST(account_credit_card_liability_and_repayment) {
    Fixture f;
    int64_t bank = f.account("Bank", AccountType::Bank, 5000000);
    int64_t card = f.account("Card", AccountType::CreditCard, 0, 1000000);
    f.expense(card, 300000);                               // purchase: liability grows, bank untouched
    Account c = f.app->accounts().get(f.uid, card);
    CHECK_EQ(c.balance, -300000);
    CHECK_EQ(c.amountOwed(), 300000);
    CHECK_EQ(c.availableFunds(), 700000);                  // available credit
    CHECK_EQ(f.bal(bank), 5000000);
    CHECK_EQ(f.total(), 4700000);                          // net position reflects the debt
    CHECK_THROWS(f.expense(card, 800000), BusinessRuleError);  // would exceed the limit
    TransferRequest r; r.sourceAccountId = bank; r.destinationAccountId = card; r.amount = 300000; r.date = "2026-03-20";
    f.app->transfers().transfer(f.uid, r);                 // repayment is a transfer, not an expense
    CHECK_EQ(f.bal(card), 0);
    CHECK_EQ(f.bal(bank), 4700000);
    CHECK_EQ(f.total(), 4700000);
}

TEST(account_multi_currency_requires_rate_and_never_mixes) {
    Fixture f;
    f.app->currency().setRate("USD", "INR", 83'500'000);   // 83.5
    int64_t inr = f.account("INR acct", AccountType::Bank, 10000000);
    int64_t usd = f.account("USD acct", AccountType::Bank, 10000, 0, "USD");   // $100.00
    Consolidated c = f.app->accounts().consolidated(f.uid, "INR");
    CHECK_EQ(c.total, 10000000 + 835000);                  // 100 USD * 83.5 = 8,350.00 INR
    CHECK_EQ(f.app->accounts().consolidated(f.uid, "USD").total, 119760 + 10000);  // inverse rate, rounded
    // A currency with no rate is reported as unconverted, never silently added.
    f.app->currency().setRate("EUR", "INR", 90'000'000);
    f.account("EUR acct", AccountType::Cash, 5000, 0, "EUR");
    Consolidated d = f.app->accounts().consolidated(f.uid, "USD");
    CHECK_EQ(d.unconverted.size(), 1u);                    // EUR->USD has no direct/inverse rate
    (void)inr; (void)usd;
}

TEST(money_parse_and_format) {
    CHECK_EQ(*money::parse("1234.5"), 123450);
    CHECK_EQ(*money::parse("1,234.56"), 123456);
    CHECK_EQ(*money::parse("0.07"), 7);
    CHECK(!money::parse("1.234"));
    CHECK(!money::parse("-5"));
    CHECK(!money::parse("abc"));
    CHECK(!money::parse("99999999999999"));
    CHECK_EQ(*money::parse("-5", true), -500);
    CHECK_EQ(money::format(123456789, "INR"), std::string("\xE2\x82\xB9" "12,34,567.89"));
    CHECK_EQ(money::format(-5, "USD"), std::string("-USD 0.05"));
    CHECK_EQ(money::format(100000000, "INR"), std::string("\xE2\x82\xB9" "10,00,000.00"));
    CHECK_EQ(money::convert(10001, 83'500'000), 835084);   // 100.01 * 83.5 = 8350.835 -> 8350.84
}
