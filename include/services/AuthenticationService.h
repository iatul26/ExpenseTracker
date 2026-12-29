#pragma once
#include <string>

namespace et {

// Password hashing with Argon2id (libsodium). The encoded hash string embeds salt and cost parameters.
class AuthenticationService {
public:
    enum class Strength { Standard, Fast };  // Fast is for unit tests only
    explicit AuthenticationService(Strength s = Strength::Standard);
    std::string hashPassword(const std::string& password) const;
    bool verifyPassword(const std::string& hash, const std::string& password) const;
    static std::string randomToken(size_t bytes = 32);  // hex
    static std::string fingerprint(const std::string& token);  // hex BLAKE2b, for DB storage
private:
    Strength strength_;
};

}  // namespace et
