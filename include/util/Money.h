#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace et::money {

// Largest absolute amount accepted for one money value (10^13 minor units = 100 billion major units).
constexpr int64_t kMaxMinor = 10'000'000'000'000LL;
constexpr int64_t kRateScale = 1'000'000;           // exchange rates are stored as integer micro-units
constexpr int64_t kMaxRateMicro = 10'000'000'000LL;  // 10,000.000000

// Parse "1234", "1,234.5", "1234.56" into minor units (2 decimals max). No floating point involved.
std::optional<int64_t> parse(const std::string& text, bool allowNegative = false);
// Parse an exchange rate with up to 6 decimals into micro-units (must be > 0).
std::optional<int64_t> parseRateMicro(const std::string& text);

// "₹1,23,456.78" (Indian grouping for INR) or "USD 1,234.56". Negative amounts get a leading '-'.
std::string format(int64_t minor, const std::string& currency);
std::string formatRate(int64_t rateMicro);

// Convert minor units using a micro-rate, rounding half away from zero. Throws ValidationError on overflow.
int64_t convert(int64_t amountMinor, int64_t rateMicro);

}  // namespace et::money
