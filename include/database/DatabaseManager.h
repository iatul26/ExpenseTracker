#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace et {

// A bindable SQL parameter: NULL, integer or text. Implicit conversions keep call sites short.
class Param {
public:
    Param() : v_(std::monostate{}) {}
    Param(std::nullptr_t) : v_(std::monostate{}) {}
    Param(int x) : v_(static_cast<int64_t>(x)) {}
    Param(long x) : v_(static_cast<int64_t>(x)) {}
    Param(long long x) : v_(static_cast<int64_t>(x)) {}
    Param(const char* s) : v_(std::string(s)) {}
    Param(std::string s) : v_(std::move(s)) {}
    template <class T, class = std::enable_if_t<std::is_integral_v<T>>>
    Param(const std::optional<T>& o) {
        if (o) v_ = static_cast<int64_t>(*o); else v_ = std::monostate{};
    }
    Param(const std::optional<std::string>& o) {
        if (o) v_ = *o; else v_ = std::monostate{};
    }
    const std::variant<std::monostate, int64_t, std::string>& value() const { return v_; }
private:
    std::variant<std::monostate, int64_t, std::string> v_;
};

// RAII wrapper over a prepared statement (parameters are always bound, never concatenated).
class Statement {
public:
    Statement(sqlite3* db, const std::string& sql, const std::vector<Param>& params);
    ~Statement();
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&& o) noexcept;
    Statement& operator=(Statement&&) = delete;

    bool step();                       // true while a row is available
    void run();                        // execute to completion (INSERT/UPDATE/DELETE)
    int64_t getInt(int col) const;
    std::string getText(int col) const;
    bool isNull(int col) const;
    std::optional<int64_t> getOptInt(int col) const;

private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};

// Owns the SQLite connection. All SQL in the application goes through here.
class DatabaseManager {
public:
    explicit DatabaseManager(const std::string& path);  // ":memory:" supported
    ~DatabaseManager();
    DatabaseManager(const DatabaseManager&) = delete;
    DatabaseManager& operator=(const DatabaseManager&) = delete;

    void applySchema(const char* sqlScript);
    Statement prepare(const std::string& sql, const std::vector<Param>& params = {});
    void execute(const std::string& sql, const std::vector<Param>& params = {});
    int64_t lastInsertId() const;
    int changes() const;

    // Scoped transaction. Outermost = BEGIN IMMEDIATE/COMMIT; nested = SAVEPOINT/RELEASE.
    // Destroying it without commit() rolls everything back.
    class Transaction {
    public:
        explicit Transaction(DatabaseManager& db);
        ~Transaction();
        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;
        void commit();
    private:
        DatabaseManager& db_;
        int level_;
        bool done_ = false;
    };
    Transaction beginTransaction() { return Transaction(*this); }

    static std::string escapeLike(const std::string& s);  // use with: LIKE ? ESCAPE '\'

private:
    friend class Transaction;
    sqlite3* db_ = nullptr;
    int depth_ = 0;
};

}  // namespace et
