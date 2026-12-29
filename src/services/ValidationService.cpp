#include "services/ValidationService.h"

#include <algorithm>
#include <cctype>

#include "util/DateUtil.h"
#include "util/Errors.h"
#include "util/Money.h"

namespace et {

std::string ValidationService::trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string ValidationService::requireText(const std::string& field, const std::string& value, size_t maxLen) {
    const std::string t = trim(value);
    if (t.empty()) throw ValidationError(field + " cannot be empty");
    if (t.size() > maxLen) throw ValidationError(field + " is too long (max " + std::to_string(maxLen) + " characters)");
    return t;
}

std::string ValidationService::optionalText(const std::string& field, const std::string& value, size_t maxLen) {
    const std::string t = trim(value);
    if (t.size() > maxLen) throw ValidationError(field + " is too long (max " + std::to_string(maxLen) + " characters)");
    return t;
}

void ValidationService::username(const std::string& v) {
    if (v.size() < 3 || v.size() > 32) throw ValidationError("Username must be 3-32 characters");
    for (unsigned char c : v)
        if (!std::isalnum(c) && c != '_' && c != '.') throw ValidationError("Username may contain only letters, digits, '_' and '.'");
}

void ValidationService::email(const std::string& v) {
    const auto at = v.find('@');
    const auto dot = v.rfind('.');
    const bool ok = v.size() <= 254 && at != std::string::npos && at > 0 && at == v.rfind('@') &&
                    dot != std::string::npos && dot > at + 1 && dot + 1 < v.size() &&
                    std::none_of(v.begin(), v.end(), [](unsigned char c) { return std::isspace(c); });
    if (!ok) throw ValidationError("Email address is not valid");
}

void ValidationService::password(const std::string& v) {
    if (v.size() < 8) throw ValidationError("Password must be at least 8 characters");
    if (v.size() > 128) throw ValidationError("Password is too long (max 128 characters)");
    const bool letter = std::any_of(v.begin(), v.end(), [](unsigned char c) { return std::isalpha(c); });
    const bool digit = std::any_of(v.begin(), v.end(), [](unsigned char c) { return std::isdigit(c); });
    if (!letter || !digit) throw ValidationError("Password must contain at least one letter and one digit");
}

void ValidationService::date(const std::string& field, const std::string& v) {
    if (!date::isValid(v)) throw ValidationError(field + " must be a valid date in YYYY-MM-DD format");
}

void ValidationService::dateRange(const std::string& from, const std::string& to) {
    date("Start date", from);
    date("End date", to);
    if (from > to) throw ValidationError("Start date must not be after end date");
}

void ValidationService::positiveAmount(int64_t minor) {
    if (minor <= 0) throw ValidationError("Amount must be greater than zero");
    if (minor > money::kMaxMinor) throw ValidationError("Amount is too large");
}

void ValidationService::currencyCode(const std::string& v) {
    const bool ok = v.size() == 3 && std::all_of(v.begin(), v.end(), [](unsigned char c) { return std::isupper(c); });
    if (!ok) throw ValidationError("Currency must be a 3-letter uppercase code such as INR");
}

void ValidationService::monthYear(int month, int year) {
    if (month < 1 || month > 12) throw ValidationError("Month must be between 1 and 12");
    if (year < 1900 || year > 2200) throw ValidationError("Year is out of range");
}

}  // namespace et
