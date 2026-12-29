#include "database/DatabaseManager.h"

#include <sqlite3.h>

#include "util/Errors.h"

namespace et {

namespace {
[[noreturn]] void fail(sqlite3* db, const std::string& what) {
    throw DatabaseError(what + ": " + sqlite3_errmsg(db), sqlite3_extended_errcode(db));
}
}  // namespace

// ---- Statement ---------------------------------------------------------------------

Statement::Statement(sqlite3* db, const std::string& sql, const std::vector<Param>& params) : db_(db) {
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt_, nullptr) != SQLITE_OK) fail(db_, "Failed to prepare SQL");
    int idx = 1;
    for (const Param& p : params) {
        int rc = SQLITE_OK;
        if (std::holds_alternative<std::monostate>(p.value()))
            rc = sqlite3_bind_null(stmt_, idx);
        else if (std::holds_alternative<int64_t>(p.value()))
            rc = sqlite3_bind_int64(stmt_, idx, std::get<int64_t>(p.value()));
        else {
            const std::string& s = std::get<std::string>(p.value());
            rc = sqlite3_bind_text(stmt_, idx, s.c_str(), static_cast<int>(s.size()), SQLITE_TRANSIENT);
        }
        if (rc != SQLITE_OK) {
            sqlite3_finalize(stmt_);
            stmt_ = nullptr;
            fail(db_, "Failed to bind parameter");
        }
        ++idx;
    }
}

Statement::~Statement() {
    if (stmt_) sqlite3_finalize(stmt_);
}

Statement::Statement(Statement&& o) noexcept : db_(o.db_), stmt_(o.stmt_) { o.stmt_ = nullptr; }

bool Statement::step() {
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) return true;
    if (rc == SQLITE_DONE) return false;
    fail(db_, "SQL execution failed");
}

void Statement::run() {
    while (step()) {}
}

int64_t Statement::getInt(int c) const { return sqlite3_column_int64(stmt_, c); }
bool Statement::isNull(int c) const { return sqlite3_column_type(stmt_, c) == SQLITE_NULL; }
std::string Statement::getText(int c) const {
    const unsigned char* t = sqlite3_column_text(stmt_, c);
    return t ? reinterpret_cast<const char*>(t) : std::string();
}
std::optional<int64_t> Statement::getOptInt(int c) const {
    if (isNull(c)) return std::nullopt;
    return getInt(c);
}

// ---- DatabaseManager --------------------------------------------------------------

DatabaseManager::DatabaseManager(const std::string& path) {
    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        const std::string msg = db_ ? sqlite3_errmsg(db_) : "out of memory";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw DatabaseError("Cannot open database '" + path + "': " + msg);
    }
    sqlite3_busy_timeout(db_, 5000);
    execute("PRAGMA foreign_keys = ON");
    if (path != ":memory:") execute("PRAGMA journal_mode = WAL");
    execute("PRAGMA synchronous = NORMAL");
}

DatabaseManager::~DatabaseManager() {
    if (db_) sqlite3_close(db_);
}

void DatabaseManager::applySchema(const char* sqlScript) {
    char* err = nullptr;
    if (sqlite3_exec(db_, sqlScript, nullptr, nullptr, &err) != SQLITE_OK) {
        const std::string msg = err ? err : "unknown error";
        sqlite3_free(err);
        throw DatabaseError("Failed to apply schema: " + msg);
    }
}

Statement DatabaseManager::prepare(const std::string& sql, const std::vector<Param>& params) {
    return Statement(db_, sql, params);
}

void DatabaseManager::execute(const std::string& sql, const std::vector<Param>& params) {
    Statement(db_, sql, params).run();
}

int64_t DatabaseManager::lastInsertId() const { return sqlite3_last_insert_rowid(db_); }
int DatabaseManager::changes() const { return sqlite3_changes(db_); }

std::string DatabaseManager::escapeLike(const std::string& s) {
    std::string out = "%";
    for (char c : s) {
        if (c == '%' || c == '_' || c == '\\') out += '\\';
        out += c;
    }
    return out + "%";
}

// ---- Transaction -----------------------------------------------------------------

DatabaseManager::Transaction::Transaction(DatabaseManager& db) : db_(db), level_(db.depth_) {
    if (level_ == 0)
        db_.execute("BEGIN IMMEDIATE");
    else
        db_.execute("SAVEPOINT sp" + std::to_string(level_));
    ++db_.depth_;
}

void DatabaseManager::Transaction::commit() {
    if (done_) return;
    if (level_ == 0)
        db_.execute("COMMIT");
    else
        db_.execute("RELEASE sp" + std::to_string(level_));
    done_ = true;
    --db_.depth_;
}

DatabaseManager::Transaction::~Transaction() {
    if (done_) return;
    try {
        if (level_ == 0) {
            db_.execute("ROLLBACK");
        } else {
            db_.execute("ROLLBACK TO sp" + std::to_string(level_));
            db_.execute("RELEASE sp" + std::to_string(level_));
        }
    } catch (...) {
        // Nothing sensible can be done in a destructor; the connection will roll back on close.
    }
    --db_.depth_;
}

}  // namespace et
