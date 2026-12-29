#pragma once
#include <cstdint>
#include <string>

namespace et {
struct User {
    int64_t id = 0;
    std::string fullName, username, email, passwordHash, createdAt;
};
}  // namespace et
