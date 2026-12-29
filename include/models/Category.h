#pragma once
#include <cstdint>
#include <string>

namespace et {

enum class CategoryType { Income, Expense };
inline std::string toDb(CategoryType t) { return t == CategoryType::Income ? "INCOME" : "EXPENSE"; }
inline CategoryType categoryTypeFromDb(const std::string& s) {
    return s == "INCOME" ? CategoryType::Income : CategoryType::Expense;
}

struct Category {
    int64_t id = 0, userId = 0;
    std::string name;
    CategoryType type = CategoryType::Expense;
    std::string description, createdAt;
};

}  // namespace et
