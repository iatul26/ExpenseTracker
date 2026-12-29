#include "services/SessionManager.h"

#include "services/AuthenticationService.h"
#include "util/Errors.h"

namespace et {

SessionManager::SessionManager(DatabaseManager& db, std::chrono::seconds ttl) : db_(db), ttl_(ttl) {
    db_.execute("DELETE FROM sessions WHERE expires_at < datetime('now')");
}

void SessionManager::login(const User& user) {
    logout();
    tokenHash_ = AuthenticationService::fingerprint(AuthenticationService::randomToken());
    db_.execute("INSERT INTO sessions(user_id, token_hash, expires_at) VALUES(?,?, datetime('now', ?))",
                {user.id, tokenHash_, "+" + std::to_string(ttl_.count()) + " seconds"});
    user_ = user;
    expiry_ = std::chrono::steady_clock::now() + ttl_;
}

void SessionManager::logout() {
    if (!tokenHash_.empty()) db_.execute("DELETE FROM sessions WHERE token_hash=?", {tokenHash_});
    tokenHash_.clear();
    user_.reset();
}

bool SessionManager::isLoggedIn() const { return user_ && std::chrono::steady_clock::now() < expiry_; }

int64_t SessionManager::currentUserId() const { return currentUser().id; }

const User& SessionManager::currentUser() const {
    if (!isLoggedIn()) throw AuthError("You must be logged in (session missing or expired)");
    return *user_;
}

void SessionManager::refreshUser(const User& user) {
    if (user_ && user_->id == user.id) user_ = user;
}

}  // namespace et
