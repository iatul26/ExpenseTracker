#pragma once
#include <ctime>
#include <map>
#include <string>

#include "database/DatabaseManager.h"
#include "managers/CategoryManager.h"
#include "models/User.h"
#include "services/AuthenticationService.h"

namespace et {

class UserManager {
public:
    UserManager(DatabaseManager& db, AuthenticationService& auth, CategoryManager& categories)
        : db_(db), auth_(auth), categories_(categories) {}

    User registerUser(const std::string& fullName, const std::string& username, const std::string& email,
                      const std::string& password);
    User login(const std::string& username, const std::string& password);  // AuthError on failure / lockout
    User getById(int64_t userId);
    User updateProfile(int64_t userId, const std::string& fullName, const std::string& email);
    void changePassword(int64_t userId, const std::string& oldPassword, const std::string& newPassword);

private:
    struct Attempts { int fails = 0; std::time_t lockedUntil = 0; };
    DatabaseManager& db_;
    AuthenticationService& auth_;
    CategoryManager& categories_;
    std::map<std::string, Attempts> attempts_;  // in-memory brute-force throttle (per process)
    std::string dummyHash_;
};

}  // namespace et
