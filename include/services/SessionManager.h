#pragma once
#include <chrono>
#include <optional>
#include <string>

#include "database/DatabaseManager.h"
#include "models/User.h"

namespace et {

// Tracks the single logged-in user of this process. Every manager call takes the user id from here,
// so the UI can never pass an arbitrary user id. Sessions expire (default 8h) and are recorded in the DB.
class SessionManager {
public:
    explicit SessionManager(DatabaseManager& db, std::chrono::seconds ttl = std::chrono::hours(8));
    void login(const User& user);
    void logout();
    bool isLoggedIn() const;
    int64_t currentUserId() const;       // throws AuthError if not logged in / expired
    const User& currentUser() const;     // throws AuthError
    void refreshUser(const User& user);  // after profile edits

private:
    DatabaseManager& db_;
    std::chrono::seconds ttl_;
    std::optional<User> user_;
    std::string tokenHash_;
    std::chrono::steady_clock::time_point expiry_;
};

}  // namespace et
