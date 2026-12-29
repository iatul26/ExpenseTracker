#pragma once
#include <cstdio>
#include <memory>
#include <string>

#include "core/ExpenseTracker.h"
#include "test_framework.h"
#include "util/Errors.h"

// Fresh in-memory application with one registered user ("alice") and helper shortcuts.
struct Fixture {
    std::unique_ptr<et::ExpenseTracker> app;
    et::User alice;
    int64_t uid = 0;

    Fixture() {
        app = std::make_unique<et::ExpenseTracker>(":memory:", et::AuthenticationService::Strength::Fast);
        alice = app->users().registerUser("Alice Example", "alice", "alice@example.com", "Passw0rdOK");
        uid = alice.id;
    }
    int64_t account(const std::string& name, et::AccountType t, int64_t opening, int64_t limit = 0, const std::string& cur = "INR") {
        et::NewAccount a;
        a.name = name; a.type = t; a.openingBalance = opening; a.creditLimit = limit; a.currency = cur;
        return app->accounts().create(uid, a);
    }
    int64_t category(const std::string& name, et::CategoryType t) {
        for (const auto& c : app->categories().list(uid, t)) if (c.name == name) return c.id;
        return 0;
    }
    int64_t income(int64_t acct, int64_t amount, const std::string& date = "2026-03-10", const std::string& cat = "Salary") {
        et::TransactionInput in; in.accountId = acct; in.type = et::TransactionType::Income; in.amount = amount;
        in.categoryId = category(cat, et::CategoryType::Income); in.date = date; in.description = "test income";
        return app->transactions().add(uid, in);
    }
    int64_t expense(int64_t acct, int64_t amount, const std::string& date = "2026-03-11", const std::string& cat = "Food") {
        et::TransactionInput in; in.accountId = acct; in.type = et::TransactionType::Expense; in.amount = amount;
        in.categoryId = category(cat, et::CategoryType::Expense); in.date = date; in.description = "test expense";
        return app->transactions().add(uid, in);
    }
    int64_t bal(int64_t acct) { return app->accounts().balance(uid, acct); }
    int64_t total(const std::string& cur = "INR") { return app->accounts().consolidated(uid, cur).total; }
};
