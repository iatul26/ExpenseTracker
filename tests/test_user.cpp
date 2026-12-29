#include "test_fixture.h"
using namespace et;

TEST(user_register_and_login) {
    Fixture f;
    User u = f.app->users().login("alice", "Passw0rdOK");
    CHECK_EQ(u.id, f.uid);
    CHECK(u.passwordHash.rfind("$argon2id$", 0) == 0);          // Argon2id, never plaintext
    CHECK(u.passwordHash.find("Passw0rdOK") == std::string::npos);
    CHECK_EQ(f.app->users().login("ALICE", "Passw0rdOK").id, f.uid);  // usernames are case-insensitive
}

TEST(user_wrong_password_rejected) {
    Fixture f;
    CHECK_THROWS(f.app->users().login("alice", "wrong-pass1"), AuthError);
    CHECK_THROWS(f.app->users().login("nobody", "Passw0rdOK"), AuthError);
}

TEST(user_lockout_after_repeated_failures) {
    Fixture f;
    for (int i = 0; i < 5; ++i) CHECK_THROWS(f.app->users().login("alice", "bad-pass-1"), AuthError);
    CHECK_THROWS(f.app->users().login("alice", "Passw0rdOK"), AuthError);  // locked even with the right password
}

TEST(user_duplicate_username_and_email_rejected) {
    Fixture f;
    CHECK_THROWS(f.app->users().registerUser("Other", "Alice", "other@example.com", "Passw0rdOK"), ValidationError);
    CHECK_THROWS(f.app->users().registerUser("Other", "other", "ALICE@example.com", "Passw0rdOK"), ValidationError);
}

TEST(user_input_validation) {
    Fixture f;
    CHECK_THROWS(f.app->users().registerUser("", "bob", "bob@example.com", "Passw0rdOK"), ValidationError);
    CHECK_THROWS(f.app->users().registerUser("Bob", "b", "bob@example.com", "Passw0rdOK"), ValidationError);
    CHECK_THROWS(f.app->users().registerUser("Bob", "bob", "not-an-email", "Passw0rdOK"), ValidationError);
    CHECK_THROWS(f.app->users().registerUser("Bob", "bob", "bob@example.com", "short1"), ValidationError);
    CHECK_THROWS(f.app->users().registerUser("Bob", "bob", "bob@example.com", "onlyletters"), ValidationError);
    CHECK_THROWS(f.app->users().registerUser("Bob", "bob'; DROP TABLE users;--", "bob@example.com", "Passw0rdOK"), ValidationError);
}

TEST(user_default_categories_created) {
    Fixture f;
    CHECK_EQ(f.app->categories().list(f.uid, CategoryType::Income).size(), 7u);
    CHECK_EQ(f.app->categories().list(f.uid, CategoryType::Expense).size(), 12u);
}

TEST(user_change_password) {
    Fixture f;
    CHECK_THROWS(f.app->users().changePassword(f.uid, "wrong", "NewPassw0rd"), AuthError);
    f.app->users().changePassword(f.uid, "Passw0rdOK", "NewPassw0rd");
    CHECK_THROWS(f.app->users().login("alice", "Passw0rdOK"), AuthError);
    CHECK_EQ(f.app->users().login("alice", "NewPassw0rd").id, f.uid);
}

TEST(user_session_required_and_logout) {
    Fixture f;
    CHECK(!f.app->session().isLoggedIn());
    CHECK_THROWS(f.app->session().currentUserId(), AuthError);
    f.app->session().login(f.alice);
    CHECK_EQ(f.app->session().currentUserId(), f.uid);
    f.app->session().logout();
    CHECK_THROWS(f.app->session().currentUserId(), AuthError);
}

TEST(user_cross_user_access_blocked) {
    Fixture f;
    User bob = f.app->users().registerUser("Bob", "bob", "bob@example.com", "Passw0rdOK");
    int64_t aliceCash = f.account("Cash", AccountType::Cash, 100000);
    int64_t aliceTx = f.income(aliceCash, 5000);
    int64_t aliceCat = f.category("Food", CategoryType::Expense);
    int64_t bobCash = 0;
    { NewAccount a; a.name = "Bob Cash"; bobCash = f.app->accounts().create(bob.id, a); }

    CHECK_THROWS(f.app->accounts().get(bob.id, aliceCash), NotFoundError);
    CHECK_THROWS(f.app->transactions().get(bob.id, aliceTx), NotFoundError);
    CHECK_THROWS(f.app->transactions().remove(bob.id, aliceTx), NotFoundError);
    CHECK_THROWS(f.app->categories().get(bob.id, aliceCat), NotFoundError);
    CHECK_THROWS(f.app->accounts().deactivate(bob.id, aliceCash), NotFoundError);

    TransactionInput in;                       // Bob tries to book an expense on Alice's account
    in.accountId = aliceCash; in.type = TransactionType::Expense; in.amount = 100; in.date = "2026-03-01";
    in.categoryId = f.category("Food", CategoryType::Expense);
    CHECK_THROWS(f.app->transactions().add(bob.id, in), NotFoundError);

    TransferRequest t;                         // Bob tries to pull money out of Alice's account
    t.sourceAccountId = aliceCash; t.destinationAccountId = bobCash; t.amount = 100; t.date = "2026-03-01";
    CHECK_THROWS(f.app->transfers().transfer(bob.id, t), NotFoundError);
    CHECK_EQ(f.bal(aliceCash), 105000);
    CHECK_EQ(f.app->transactions().search(bob.id, {}).size(), 0u);
}

TEST(user_database_enforces_ownership_even_without_app_checks) {
    Fixture f;
    User bob = f.app->users().registerUser("Bob", "bob", "bob@example.com", "Passw0rdOK");
    int64_t aliceCash = f.account("Cash", AccountType::Cash, 0);
    int64_t cat = f.category("Food", CategoryType::Expense);
    // Raw SQL bypassing every manager: composite foreign keys must still reject cross-user rows.
    CHECK_THROWS(f.app->db().execute(
        "INSERT INTO transactions(user_id,account_id,category_id,transaction_type,amount,currency,transaction_date) VALUES(?,?,?,'EXPENSE',100,'INR','2026-01-01')",
        {bob.id, aliceCash, cat}), DatabaseError);
}

TEST(user_sql_injection_is_inert) {
    Fixture f;
    int64_t cash = f.account("Cash", AccountType::Cash, 1000);
    f.income(cash, 500);
    TransactionFilter flt;
    flt.keyword = "x'; DELETE FROM transactions; --";
    CHECK_EQ(f.app->transactions().search(f.uid, flt).size(), 0u);
    CHECK_EQ(f.app->transactions().search(f.uid, {}).size(), 1u);
}
