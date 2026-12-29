#include "managers/CategoryManager.h"

#include "services/ValidationService.h"
#include "util/Errors.h"

namespace et {

namespace {
const char* kIncomeDefaults[] = {"Salary", "Business", "Freelancing", "Investment Returns", "Gifts", "Rental Income", "Other"};
const char* kExpenseDefaults[] = {"Food", "Transportation", "Shopping", "Education", "Healthcare", "Entertainment",
                                  "Bills and Utilities", "Rent", "Travel", "Groceries", "Personal Care", "Other"};
const char* kSelect = "SELECT category_id,user_id,category_name,category_type,description,created_at FROM categories ";
Category read(Statement& st) {
    Category c;
    c.id = st.getInt(0);
    c.userId = st.getInt(1);
    c.name = st.getText(2);
    c.type = categoryTypeFromDb(st.getText(3));
    c.description = st.getText(4);
    c.createdAt = st.getText(5);
    return c;
}
}  // namespace

void CategoryManager::seedDefaults(int64_t userId) {
    auto tx = db_.beginTransaction();
    for (auto n : kIncomeDefaults)
        db_.execute("INSERT OR IGNORE INTO categories(user_id,category_name,category_type) VALUES(?,?,'INCOME')", {userId, n});
    for (auto n : kExpenseDefaults)
        db_.execute("INSERT OR IGNORE INTO categories(user_id,category_name,category_type) VALUES(?,?,'EXPENSE')", {userId, n});
    tx.commit();
}

int64_t CategoryManager::create(int64_t userId, const std::string& name, CategoryType type, const std::string& description) {
    const std::string n = ValidationService::requireText("Category name", name, 50);
    const std::string d = ValidationService::optionalText("Description", description, 200);
    try {
        db_.execute("INSERT INTO categories(user_id,category_name,category_type,description) VALUES(?,?,?,?)",
                    {userId, n, toDb(type), d});
    } catch (const DatabaseError& e) {
        if (e.isConstraintViolation()) throw ValidationError("A category named '" + n + "' already exists for that type");
        throw;
    }
    return db_.lastInsertId();
}

void CategoryManager::update(int64_t userId, int64_t categoryId, const std::string& name, const std::string& description) {
    get(userId, categoryId);
    const std::string n = ValidationService::requireText("Category name", name, 50);
    const std::string d = ValidationService::optionalText("Description", description, 200);
    try {
        db_.execute("UPDATE categories SET category_name=?, description=? WHERE category_id=? AND user_id=?",
                    {n, d, categoryId, userId});
    } catch (const DatabaseError& e) {
        if (e.isConstraintViolation()) throw ValidationError("A category named '" + n + "' already exists for that type");
        throw;
    }
}

Category CategoryManager::get(int64_t userId, int64_t categoryId) {
    auto st = db_.prepare(std::string(kSelect) + "WHERE category_id=? AND user_id=?", {categoryId, userId});
    if (!st.step()) throw NotFoundError("Category " + std::to_string(categoryId) + " not found");
    return read(st);
}

std::vector<Category> CategoryManager::list(int64_t userId, std::optional<CategoryType> type) {
    std::vector<Category> out;
    std::string sql = std::string(kSelect) + "WHERE user_id=?";
    std::vector<Param> p{userId};
    if (type) {
        sql += " AND category_type=?";
        p.emplace_back(toDb(*type));
    }
    auto st = db_.prepare(sql + " ORDER BY category_type, category_name", p);
    while (st.step()) out.push_back(read(st));
    return out;
}

int64_t CategoryManager::usageCount(int64_t userId, int64_t categoryId) {
    auto st = db_.prepare("SELECT COUNT(*) FROM transactions WHERE user_id=? AND category_id=?", {userId, categoryId});
    st.step();
    return st.getInt(0);
}

void CategoryManager::remove(int64_t userId, int64_t categoryId, std::optional<int64_t> reassignToId) {
    auto tx = db_.beginTransaction();
    const Category cat = get(userId, categoryId);
    {
        auto st = db_.prepare("SELECT COUNT(*) FROM budgets WHERE user_id=? AND category_id=?", {userId, categoryId});
        st.step();
        if (st.getInt(0) > 0)
            throw BusinessRuleError("Category has budgets. Delete those budgets first.");
    }
    if (usageCount(userId, categoryId) > 0) {
        if (!reassignToId) throw BusinessRuleError("Category is used by transactions; choose a category to reassign them to.");
        if (*reassignToId == categoryId) throw ValidationError("Cannot reassign a category to itself");
        const Category target = get(userId, *reassignToId);
        if (target.type != cat.type) throw ValidationError("Reassignment target must be of the same type (income/expense)");
        db_.execute("UPDATE transactions SET category_id=?, updated_at=datetime('now') WHERE user_id=? AND category_id=?",
                    {*reassignToId, userId, categoryId});
    }
    db_.execute("DELETE FROM categories WHERE category_id=? AND user_id=?", {categoryId, userId});
    tx.commit();
}

}  // namespace et
