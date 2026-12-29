#include "services/AuthenticationService.h"

#include <sodium.h>

#include <vector>

#include "util/Errors.h"

namespace et {

AuthenticationService::AuthenticationService(Strength s) : strength_(s) {
    if (sodium_init() < 0) throw AppError("Failed to initialise libsodium");
}

std::string AuthenticationService::hashPassword(const std::string& password) const {
    char out[crypto_pwhash_STRBYTES];
    const unsigned long long ops = strength_ == Strength::Fast ? crypto_pwhash_OPSLIMIT_MIN : crypto_pwhash_OPSLIMIT_INTERACTIVE;
    const size_t mem = strength_ == Strength::Fast ? crypto_pwhash_MEMLIMIT_MIN : crypto_pwhash_MEMLIMIT_INTERACTIVE;
    if (crypto_pwhash_str_alg(out, password.c_str(), password.size(), ops, mem, crypto_pwhash_ALG_ARGON2ID13) != 0)
        throw AppError("Password hashing failed (out of memory?)");
    return out;
}

bool AuthenticationService::verifyPassword(const std::string& hash, const std::string& password) const {
    return crypto_pwhash_str_verify(hash.c_str(), password.c_str(), password.size()) == 0;
}

std::string AuthenticationService::randomToken(size_t bytes) {
    std::vector<unsigned char> buf(bytes);
    randombytes_buf(buf.data(), buf.size());
    std::string hex(bytes * 2 + 1, '\0');
    sodium_bin2hex(hex.data(), hex.size(), buf.data(), buf.size());
    hex.resize(bytes * 2);
    return hex;
}

std::string AuthenticationService::fingerprint(const std::string& token) {
    unsigned char h[32];
    crypto_generichash(h, sizeof h, reinterpret_cast<const unsigned char*>(token.data()), token.size(), nullptr, 0);
    std::string hex(sizeof h * 2 + 1, '\0');
    sodium_bin2hex(hex.data(), hex.size(), h, sizeof h);
    hex.resize(sizeof h * 2);
    return hex;
}

}  // namespace et
