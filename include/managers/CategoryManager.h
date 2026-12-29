#pragma once
#include <optional>
#include <vector>

#include "database/DatabaseManager.h"
#include "models/Category.h"

namespace et {

class CategoryManager {
public:
    explicit CategoryManager(DatabaseManager& db) : db_(db) {}

    void seedDefaults(int64_t userId);  // called on registration
    int64_t create(int64_t userId, const std::string& name, CategoryType type, const std::string& description = "");
    void update(int64_t userId, int64_t categoryId, const std::string& name, const std::string& description);
    // Deleting a category that transactions use requires reassignToId (same type, same owner).
    void remove(int64_t userId, int64_t categoryId, std::optional<int64_t> reassignToId = std::nullopt);
    Category get(int64_t userId, int64_t categoryId);  // NotFoundError if missing or not owned
    std::vector<Category> list(int64_t userId, std::optional<CategoryType> type = std::nullopt);
    int64_t usageCount(int64_t userId, int64_t categoryId);

private:
    DatabaseManager& db_;
};

}  // namespace et
