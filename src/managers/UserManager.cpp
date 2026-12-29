#include "managers/UserManager.h"

#include <algorithm>

#include "services/ValidationService.h"
#include "util/Errors.h"

namespace et {

namespace {
const char* kSelect = "SELECT user_id,full_name,username,email,password_hash,created_at FROM users ";
User read(Statement& st) {
    User u;
    u.id = st.getInt(0);
    u.fullName = st.getText(1);
    u.username = st.getText(2);
    u.email = st.getText(3);
    u.passwordHash = st.getText(4);
    u.createdAt = st.getText(5);
    return u;
}
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}
constexpr int kMaxFails = 5;
constexpr int kLockSeconds = 300;
}  // namespace

User UserManager::registerUser(const std::string& fullName, const std::string& usernameIn, const std::string& emailIn,
                               const std::string& password) {
    const std::string name = ValidationService::requireText("Full name", fullName, 100);
    const std::string username = ValidationService::trim(usernameIn);
    const std::string email = ValidationService::trim(emailIn);
    ValidationService::username(username);
    ValidationService::email(email);
    ValidationService::password(password);

    const std::string hash = auth_.hashPassword(password);  // slow; done before taking the write lock
    auto tx = db_.beginTransaction();
    {
        auto st = db_.prepare("SELECT 1 FROM users WHERE username=?", {username});
        if (st.step()) throw ValidationError("Username is already taken");
    }
    {
        auto st = db_.prepare("SELECT 1 FROM users WHERE email=?", {email});
        if (st.step()) throw ValidationError("Email is already registered");
    }
    db_.execute("INSERT INTO users(full_name,username,email,password_hash) VALUES(?,?,?,?)", {name, username, email, hash});
    const int64_t id = db_.lastInsertId();
    categories_.seedDefaults(id);
    tx.commit();
    return getById(id);
}

User UserManager::login(const std::string& usernameIn, const std::string& password) {
    const std::string username = ValidationService::trim(usernameIn);
    const std::string key = lower(username);
    Attempts& a = attempts_[key];
    const std::time_t now = std::time(nullptr);
    if (a.lockedUntil > now)
        throw AuthError("Too many failed attempts. Try again in " + std::to_string(a.lockedUntil - now) + " seconds.");

    auto st = db_.prepare(std::string(kSelect) + "WHERE username=?", {username});
    bool ok = false;
    User u;
    if (st.step()) {
        u = read(st);
        ok = auth_.verifyPassword(u.passwordHash, password);
    } else {
        // Burn comparable time so response timing does not reveal whether the username exists.
        if (dummyHash_.empty()) dummyHash_ = auth_.hashPassword("dummy-password-1");
        auth_.verifyPassword(dummyHash_, password);
    }
    if (!ok) {
        if (++a.fails >= kMaxFails) {
            a.lockedUntil = now + kLockSeconds;
            a.fails = 0;
        }
        throw AuthError("Invalid username or password");
    }
    attempts_.erase(key);
    return u;
}

User UserManager::getById(int64_t userId) {
    auto st = db_.prepare(std::string(kSelect) + "WHERE user_id=?", {userId});
    if (!st.step()) throw NotFoundError("User not found");
    return read(st);
}

User UserManager::updateProfile(int64_t userId, const std::string& fullName, const std::string& emailIn) {
    const std::string name = ValidationService::requireText("Full name", fullName, 100);
    const std::string email = ValidationService::trim(emailIn);
    ValidationService::email(email);
    {
        auto st = db_.prepare("SELECT 1 FROM users WHERE email=? AND user_id<>?", {email, userId});
        if (st.step()) throw ValidationError("Email is already registered to another user");
    }
    db_.execute("UPDATE users SET full_name=?, email=? WHERE user_id=?", {name, email, userId});
    return getById(userId);
}

void UserManager::changePassword(int64_t userId, const std::string& oldPassword, const std::string& newPassword) {
    const User u = getById(userId);
    if (!auth_.verifyPassword(u.passwordHash, oldPassword)) throw AuthError("Current password is incorrect");
    ValidationService::password(newPassword);
    if (oldPassword == newPassword) throw ValidationError("New password must differ from the current one");
    db_.execute("UPDATE users SET password_hash=? WHERE user_id=?", {auth_.hashPassword(newPassword), userId});
}

}  // namespace et
