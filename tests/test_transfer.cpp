#include "test_fixture.h"
using namespace et;

static TransferRequest req(int64_t from, int64_t to, int64_t amt) {
    TransferRequest r; r.sourceAccountId = from; r.destinationAccountId = to; r.amount = amt; r.date = "2026-03-15"; r.description = "t";
    return r;
}

TEST(transfer_moves_money_and_keeps_total) {
    Fixture f;
    int64_t bank = f.account("Bank", AccountType::Bank, 1500000);
    int64_t cash = f.account("Cash", AccountType::Cash, 200000);
    const int64_t before = f.total();
    f.app->transfers().transfer(f.uid, req(bank, cash, 500000));   // the ₹5,000 example
    CHECK_EQ(f.bal(bank), 1000000);
    CHECK_EQ(f.bal(cash), 700000);
    CHECK_EQ(f.total(), before);
}

TEST(transfer_is_neither_income_nor_expense) {
    Fixture f;
    int64_t bank = f.account("Bank", AccountType::Bank, 1000000);
    int64_t cash = f.account("Cash", AccountType::Cash, 0);
    f.app->transfers().transfer(f.uid, req(bank, cash, 300000));
    auto x = f.app->reports().incomeVsExpense(f.uid, "2026-01-01", "2026-12-31", "INR");
    CHECK_EQ(x.income, 0);
    CHECK_EQ(x.expense, 0);
    TransactionFilter inc; inc.types = {TransactionType::Income, TransactionType::Expense};
    CHECK_EQ(f.app->transactions().search(f.uid, inc).size(), 0u);
    TransactionFilter legs; legs.types = {TransactionType::TransferIn, TransactionType::TransferOut};
    CHECK_EQ(f.app->transactions().search(f.uid, legs).size(), 2u);   // both sides recorded
    CHECK_EQ(f.app->transfers().search(f.uid, {}).size(), 1u);
}

TEST(transfer_rejects_invalid_requests) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 100000);
    int64_t b = f.account("B", AccountType::Bank, 0);
    CHECK_THROWS(f.app->transfers().transfer(f.uid, req(a, a, 100)), ValidationError);     // same account
    CHECK_THROWS(f.app->transfers().transfer(f.uid, req(a, b, 0)), ValidationError);       // zero
    CHECK_THROWS(f.app->transfers().transfer(f.uid, req(a, b, -5)), ValidationError);      // negative
    CHECK_THROWS(f.app->transfers().transfer(f.uid, req(a, b, 100001)), BusinessRuleError);// insufficient funds
    CHECK_THROWS(f.app->transfers().transfer(f.uid, req(a, 777, 100)), NotFoundError);     // unknown destination
    TransferRequest bad = req(a, b, 100); bad.date = "2026-13-01";
    CHECK_THROWS(f.app->transfers().transfer(f.uid, bad), ValidationError);
    f.app->accounts().deactivate(f.uid, b);
    CHECK_THROWS(f.app->transfers().transfer(f.uid, req(a, b, 100)), BusinessRuleError);   // inactive destination
    CHECK_EQ(f.bal(a), 100000);
    CHECK_EQ(f.app->transfers().search(f.uid, {}).size(), 0u);
}

TEST(transfer_rolls_back_completely_on_simulated_failure) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 100000);
    int64_t b = f.account("B", AccountType::Bank, 0);
    f.app->transfers().setFailureInjector([] { throw std::runtime_error("disk exploded"); });  // after the first leg is written
    CHECK_THROWS(f.app->transfers().transfer(f.uid, req(a, b, 40000)), std::runtime_error);
    f.app->transfers().setFailureInjector(nullptr);
    CHECK_EQ(f.bal(a), 100000);                                   // no half-applied transfer
    CHECK_EQ(f.bal(b), 0);
    CHECK_EQ(f.app->transfers().search(f.uid, {}).size(), 0u);
    CHECK_EQ(f.app->transactions().search(f.uid, {}).size(), 0u);
    f.app->transfers().transfer(f.uid, req(a, b, 40000));         // connection still healthy afterwards
    CHECK_EQ(f.bal(b), 40000);
}

TEST(transfer_cross_currency_needs_explicit_rate) {
    Fixture f;
    f.app->currency().setRate("USD", "INR", 83'250'000);
    int64_t inr = f.account("INR", AccountType::Bank, 1000000);
    int64_t usd = f.account("USD", AccountType::Bank, 0, 0, "USD");
    CHECK_THROWS(f.app->transfers().transfer(f.uid, req(inr, usd, 832500)), ValidationError);   // no rate given
    TransferRequest r = req(inr, usd, 832500);                                                   // ₹8,325.00
    r.exchangeRateMicro = 12'000;                                                                 // 0.012 USD per INR
    f.app->transfers().transfer(f.uid, r);
    TransferView v = f.app->transfers().search(f.uid, {}).front();
    CHECK_EQ(v.transfer.sourceAmount, 832500);
    CHECK_EQ(v.transfer.destinationAmount, 9990);                                                 // $99.90
    CHECK_EQ(v.transfer.exchangeRateMicro, 12'000);
    CHECK_EQ(v.transfer.sourceCurrency, std::string("INR"));
    CHECK_EQ(v.transfer.destinationCurrency, std::string("USD"));
    CHECK_EQ(f.bal(usd), 9990);
    CHECK_EQ(f.bal(inr), 167500);
    TransferRequest same = req(inr, f.account("INR2", AccountType::Bank, 0), 100);
    same.exchangeRateMicro = 2'000'000;
    CHECK_THROWS(f.app->transfers().transfer(f.uid, same), ValidationError);                      // rate meaningless for same currency
}

TEST(transfer_reverse_restores_everything) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 100000);
    int64_t b = f.account("B", AccountType::Bank, 0);
    int64_t id = f.app->transfers().transfer(f.uid, req(a, b, 25000));
    f.app->transfers().reverse(f.uid, id);
    CHECK_EQ(f.bal(a), 100000);
    CHECK_EQ(f.bal(b), 0);
    CHECK_EQ(f.app->transactions().search(f.uid, {}).size(), 0u);
}

TEST(transfer_reverse_blocked_if_destination_already_spent) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 100000);
    int64_t b = f.account("B", AccountType::Bank, 0);
    int64_t id = f.app->transfers().transfer(f.uid, req(a, b, 25000));
    f.expense(b, 20000);
    CHECK_THROWS(f.app->transfers().reverse(f.uid, id), BusinessRuleError);
    CHECK_EQ(f.bal(a), 75000);
    CHECK_EQ(f.bal(b), 5000);
}

TEST(transfer_legs_cannot_be_edited_as_ordinary_transactions) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 100000);
    int64_t b = f.account("B", AccountType::Bank, 0);
    f.app->transfers().transfer(f.uid, req(a, b, 1000));
    TransactionFilter legs; legs.types = {TransactionType::TransferOut};
    int64_t leg = f.app->transactions().search(f.uid, legs).front().tx.id;
    CHECK_THROWS(f.app->transactions().remove(f.uid, leg), BusinessRuleError);
}

TEST(transfer_search_and_filter) {
    Fixture f;
    int64_t a = f.account("A", AccountType::Bank, 1000000);
    int64_t b = f.account("B", AccountType::Bank, 0);
    int64_t c = f.account("C", AccountType::Bank, 0);
    TransferRequest r1 = req(a, b, 1000); r1.date = "2026-01-10";
    TransferRequest r2 = req(a, c, 2000); r2.date = "2026-02-10"; r2.description = "rent share";
    f.app->transfers().transfer(f.uid, r1);
    f.app->transfers().transfer(f.uid, r2);
    TransferFilter t; t.accountId = b;
    CHECK_EQ(f.app->transfers().search(f.uid, t).size(), 1u);
    t = {}; t.dateFrom = "2026-02-01";
    CHECK_EQ(f.app->transfers().search(f.uid, t).size(), 1u);
    t = {}; t.keyword = "rent";
    CHECK_EQ(f.app->transfers().search(f.uid, t).size(), 1u);
    t = {}; t.keyword = "10";                                      // amount 10.00
    CHECK_EQ(f.app->transfers().search(f.uid, t).size(), 1u);
}
