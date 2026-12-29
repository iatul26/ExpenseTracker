#include "services/CurrencyService.h"

#include "services/ValidationService.h"
#include "util/Errors.h"
#include "util/Money.h"

namespace et {

bool CurrencyService::isKnown(const std::string& code) {
    if (code == kBase) return true;
    auto st = db_.prepare("SELECT 1 FROM exchange_rates WHERE from_currency=? OR to_currency=? LIMIT 1", {code, code});
    return st.step();
}

std::optional<int64_t> CurrencyService::rateMicro(const std::string& from, const std::string& to) {
    if (from == to) return money::kRateScale;
    {
        auto st = db_.prepare("SELECT rate_micro FROM exchange_rates WHERE from_currency=? AND to_currency=?", {from, to});
        if (st.step()) return st.getInt(0);
    }
    auto st = db_.prepare("SELECT rate_micro FROM exchange_rates WHERE from_currency=? AND to_currency=?", {to, from});
    if (st.step()) {
        const int64_t inv = st.getInt(0);  // 1 'to' = inv/1e6 'from'  =>  1 'from' = 1e12/inv 'to'
        const int64_t r = (money::kRateScale * money::kRateScale + inv / 2) / inv;
        return r > 0 ? std::optional<int64_t>(r) : std::nullopt;
    }
    return std::nullopt;
}

std::optional<int64_t> CurrencyService::convert(int64_t amount, const std::string& from, const std::string& to) {
    if (from == to) return amount;
    const auto r = rateMicro(from, to);
    if (!r) return std::nullopt;
    return money::convert(amount, *r);
}

void CurrencyService::setRate(const std::string& from, const std::string& to, int64_t rateMicro) {
    ValidationService::currencyCode(from);
    ValidationService::currencyCode(to);
    if (from == to) throw ValidationError("Source and target currencies must differ");
    if (rateMicro <= 0 || rateMicro > money::kMaxRateMicro) throw ValidationError("Exchange rate is out of range");
    auto tx = db_.beginTransaction();
    db_.execute("DELETE FROM exchange_rates WHERE from_currency=? AND to_currency=?", {to, from});  // keep one direction
    db_.execute(
        "INSERT INTO exchange_rates(from_currency,to_currency,rate_micro) VALUES(?,?,?) "
        "ON CONFLICT(from_currency,to_currency) DO UPDATE SET rate_micro=excluded.rate_micro, updated_at=datetime('now')",
        {from, to, rateMicro});
    tx.commit();
}

std::vector<ExchangeRate> CurrencyService::listRates() {
    std::vector<ExchangeRate> out;
    auto st = db_.prepare("SELECT from_currency,to_currency,rate_micro,updated_at FROM exchange_rates ORDER BY 1,2");
    while (st.step()) out.push_back({st.getText(0), st.getText(1), st.getInt(2), st.getText(3)});
    return out;
}

}  // namespace et
