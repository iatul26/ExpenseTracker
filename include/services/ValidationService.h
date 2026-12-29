#pragma once
#include <cstdint>
#include <string>

namespace et {

// Stateless input validation. Every function throws ValidationError with a user-presentable message.
class ValidationService {
public:
    static std::string trim(const std::string& s);
    static std::string requireText(const std::string& field, const std::string& value, size_t maxLen);
    static std::string optionalText(const std::string& field, const std::string& value, size_t maxLen);
    static void username(const std::string& v);
    static void email(const std::string& v);
    static void password(const std::string& v);
    static void date(const std::string& field, const std::string& v);
    static void dateRange(const std::string& from, const std::string& to);
    static void positiveAmount(int64_t minor);
    static void currencyCode(const std::string& v);
    static void monthYear(int month, int year);
};

}  // namespace et
