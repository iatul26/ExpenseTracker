#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace et {

// Income and Expense are modelled as values of TransactionType rather than subclasses: they share all
// fields and behaviour, so inheritance would add nothing but virtual dispatch (composition > inheritance).
enum class TransactionType { Income, Expense, TransferIn, TransferOut };

inline std::string toDb(TransactionType t) {
    switch (t) {
        case TransactionType::Income: return "INCOME";
        case TransactionType::Expense: return "EXPENSE";
        case TransactionType::TransferIn: return "TRANSFER_IN";
        default: return "TRANSFER_OUT";
    }
}
inline TransactionType transactionTypeFromDb(const std::string& s) {
    if (s == "INCOME") return TransactionType::Income;
    if (s == "EXPENSE") return TransactionType::Expense;
    if (s == "TRANSFER_IN") return TransactionType::TransferIn;
    return TransactionType::TransferOut;
}
inline bool increasesBalance(TransactionType t) {
    return t == TransactionType::Income || t == TransactionType::TransferIn;
}
inline bool isTransferLeg(TransactionType t) {
    return t == TransactionType::TransferIn || t == TransactionType::TransferOut;
}

struct Transaction {
    int64_t id = 0, userId = 0, accountId = 0;
    std::optional<int64_t> categoryId, transferId;
    TransactionType type = TransactionType::Expense;
    int64_t amount = 0;  // always positive minor units; sign comes from type
    std::string currency, description, date, paymentMethod, createdAt, updatedAt;
};

// Transaction joined with display names, as returned by searches and statements.
struct TransactionView {
    Transaction tx;
    std::string accountName, categoryName;  // categoryName empty for transfer legs
};

// Input for creating/editing an income or expense.
struct TransactionInput {
    std::optional<int64_t> accountId;  // empty = user's default account
    int64_t categoryId = 0;
    TransactionType type = TransactionType::Expense;
    int64_t amount = 0;
    std::string description, date, paymentMethod = "Other";
};

enum class SortOrder { LatestFirst, OldestFirst, HighestAmount, LowestAmount };

struct TransactionFilter {
    std::vector<TransactionType> types;  // empty = all
    std::optional<int64_t> accountId, categoryId, minAmount, maxAmount;
    std::optional<std::string> dateFrom, dateTo, keyword, paymentMethod;
    SortOrder sort = SortOrder::LatestFirst;
    int limit = 0;  // 0 = unlimited
};

}  // namespace et
