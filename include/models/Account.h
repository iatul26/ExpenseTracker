#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace et {

enum class AccountType { Cash, Savings, Bank, Current, DigitalWallet, CreditCard, Other };

inline std::string toDb(AccountType t) {
    switch (t) {
        case AccountType::Cash: return "CASH";
        case AccountType::Savings: return "SAVINGS";
        case AccountType::Bank: return "BANK";
        case AccountType::Current: return "CURRENT";
        case AccountType::DigitalWallet: return "DIGITAL_WALLET";
        case AccountType::CreditCard: return "CREDIT_CARD";
        default: return "OTHER";
    }
}
inline std::optional<AccountType> accountTypeFromDb(const std::string& s) {
    for (auto t : {AccountType::Cash, AccountType::Savings, AccountType::Bank, AccountType::Current,
                   AccountType::DigitalWallet, AccountType::CreditCard, AccountType::Other})
        if (toDb(t) == s) return t;
    return std::nullopt;
}
inline std::string displayName(AccountType t) {
    switch (t) {
        case AccountType::Cash: return "Cash";
        case AccountType::Savings: return "Savings Account";
        case AccountType::Bank: return "Bank Account";
        case AccountType::Current: return "Current Account";
        case AccountType::DigitalWallet: return "Digital Wallet";
        case AccountType::CreditCard: return "Credit Card";
        default: return "Other";
    }
}

struct Account {
    int64_t id = 0, userId = 0;
    std::string name;
    AccountType type = AccountType::Other;
    int64_t openingBalance = 0;   // minor units
    std::string currency = "INR";
    std::string description;
    int64_t creditLimit = 0;      // overdraft / card limit, minor units
    std::string createdAt;
    bool isActive = true, isDefault = false;
    int64_t balance = 0;          // derived from the ledger by AccountManager (never stored)

    // For credit cards a negative balance is the amount owed (liability).
    int64_t amountOwed() const { return balance < 0 ? -balance : 0; }
    int64_t availableFunds() const { return balance + creditLimit; }  // spendable incl. limit
};

}  // namespace et
