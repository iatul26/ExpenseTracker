#include "core/ExpenseTracker.h"

#include "SchemaSql.h"
#include "ui/Menu.h"

namespace et {

namespace {
// Member initialisers run in declaration order; the schema must exist before SessionManager touches the DB.
DatabaseManager& prepared(DatabaseManager& db) {
    db.applySchema(kSchemaSql);
    return db;
}
}  // namespace

ExpenseTracker::ExpenseTracker(const std::string& dbPath, AuthenticationService::Strength strength)
    : db_(dbPath),
      auth_(strength),
      session_(prepared(db_)),
      currency_(db_),
      categories_(db_),
      users_(db_, auth_, categories_),
      accounts_(db_, currency_),
      transactions_(db_, accounts_, categories_),
      transfers_(db_, accounts_),
      budgets_(db_, accounts_, categories_, currency_),
      reports_(db_, accounts_, budgets_, transactions_, currency_) {}

int ExpenseTracker::run() {
    Menu menu(*this);
    return menu.run();
}

}  // namespace et
