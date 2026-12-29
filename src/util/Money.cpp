#include "util/Money.h"

#include <algorithm>
#include <cctype>

#include "util/Errors.h"

namespace et::money {

namespace {

std::optional<int64_t> parseScaled(std::string s, int decimals, int64_t limit, bool allowNegative) {
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return c == ',' || std::isspace(c); }), s.end());
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) {
        neg = s[i] == '-';
        ++i;
    }
    if (neg && !allowNegative) return std::nullopt;

    int64_t v = 0;
    bool anyDigit = false, seenDot = false;
    int frac = 0;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (std::isdigit(static_cast<unsigned char>(c))) {
            if (seenDot && frac >= decimals) return std::nullopt;  // too many decimal places
            const int d = c - '0';
            if (v > (limit - d) / 10) return std::nullopt;         // would exceed limit
            v = v * 10 + d;
            anyDigit = true;
            if (seenDot) ++frac;
        } else if (c == '.' && !seenDot) {
            seenDot = true;
        } else {
            return std::nullopt;
        }
    }
    if (!anyDigit) return std::nullopt;
    for (int k = frac; k < decimals; ++k) {
        if (v > limit / 10) return std::nullopt;
        v *= 10;
    }
    if (v > limit) return std::nullopt;
    return neg ? -v : v;
}

// Insert thousands separators. Indian: 12,34,567 ; Western: 1,234,567.
std::string group(uint64_t n, bool indian) {
    const std::string d = std::to_string(n);
    std::string out;
    const int len = static_cast<int>(d.size());
    for (int i = 0; i < len; ++i) {
        const int fromRight = len - i;  // digits left including this one
        out += d[i];
        if (fromRight <= 1) continue;
        const bool sep = indian ? (fromRight >= 4 && fromRight % 2 == 0) : ((fromRight - 1) % 3 == 0);
        if (sep) out += ',';
    }
    return out;
}

}  // namespace

std::optional<int64_t> parse(const std::string& text, bool allowNegative) {
    return parseScaled(text, 2, kMaxMinor, allowNegative);
}

std::optional<int64_t> parseRateMicro(const std::string& text) {
    auto v = parseScaled(text, 6, kMaxRateMicro, false);
    if (v && *v <= 0) return std::nullopt;
    return v;
}

std::string format(int64_t minor, const std::string& currency) {
    const bool neg = minor < 0;
    const uint64_t a = neg ? static_cast<uint64_t>(-(minor + 1)) + 1 : static_cast<uint64_t>(minor);
    const uint64_t frac = a % 100;
    std::string out = neg ? "-" : "";
    out += currency == "INR" ? "\xE2\x82\xB9" : currency + " ";  // ₹
    out += group(a / 100, currency == "INR") + "." + (frac < 10 ? "0" : "") + std::to_string(frac);
    return out;
}

std::string formatRate(int64_t rateMicro) {
    std::string frac = std::to_string(rateMicro % kRateScale);
    frac.insert(0, 6 - frac.size(), '0');
    while (frac.size() > 2 && frac.back() == '0') frac.pop_back();
    return std::to_string(rateMicro / kRateScale) + "." + frac;
}

int64_t convert(int64_t amountMinor, int64_t rateMicro) {
    if (rateMicro <= 0) throw ValidationError("Exchange rate must be positive");
    const bool neg = amountMinor < 0;
    const uint64_t a = neg ? static_cast<uint64_t>(-(amountMinor + 1)) + 1 : static_cast<uint64_t>(amountMinor);
    const uint64_t r = static_cast<uint64_t>(rateMicro);
    const uint64_t scale = static_cast<uint64_t>(kRateScale);
    const uint64_t hi = a / scale, lo = a % scale;
    if (hi != 0 && r > static_cast<uint64_t>(INT64_MAX) / hi) throw ValidationError("Converted amount is too large");
    const uint64_t result = hi * r + (lo * r + scale / 2) / scale;
    if (result > static_cast<uint64_t>(INT64_MAX)) throw ValidationError("Converted amount is too large");
    return neg ? -static_cast<int64_t>(result) : static_cast<int64_t>(result);
}

}  // namespace et::money
