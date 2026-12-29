#include "managers/TransferManager.h"

#include "services/ValidationService.h"
#include "util/Errors.h"
#include "util/Money.h"

namespace et {

namespace {
const char* kSelect =
    "SELECT f.transfer_id,f.user_id,f.source_account_id,f.destination_account_id,f.source_amount,f.destination_amount,"
    "f.source_currency,f.destination_currency,f.exchange_rate_micro,f.description,f.transfer_date,f.created_at,"
    "s.account_name,d.account_name FROM transfers f "
    "JOIN accounts s ON s.account_id=f.source_account_id JOIN accounts d ON d.account_id=f.destination_account_id ";

TransferView read(Statement& st) {
    TransferView v;
    Transfer& t = v.transfer;
    t.id = st.getInt(0);
    t.userId = st.getInt(1);
    t.sourceAccountId = st.getInt(2);
    t.destinationAccountId = st.getInt(3);
    t.sourceAmount = st.getInt(4);
    t.destinationAmount = st.getInt(5);
    t.sourceCurrency = st.getText(6);
    t.destinationCurrency = st.getText(7);
    t.exchangeRateMicro = st.getInt(8);
    t.description = st.getText(9);
    t.date = st.getText(10);
    t.createdAt = st.getText(11);
    v.sourceName = st.getText(12);
    v.destinationName = st.getText(13);
    return v;
}
}  // namespace

int64_t TransferManager::transfer(int64_t userId, const TransferRequest& r) {
    ValidationService::positiveAmount(r.amount);
    ValidationService::date("Transfer date", r.date);
    const std::string desc = ValidationService::optionalText("Description", r.description, 200);
    if (r.sourceAccountId == r.destinationAccountId) throw ValidationError("Source and destination accounts must be different");

    auto tx = db_.beginTransaction();
    const Account src = accounts_.get(userId, r.sourceAccountId);  // NotFoundError if not owned
    const Account dst = accounts_.get(userId, r.destinationAccountId);
    if (!src.isActive) throw BusinessRuleError("Source account '" + src.name + "' is inactive");
    if (!dst.isActive) throw BusinessRuleError("Destination account '" + dst.name + "' is inactive");

    int64_t rate = money::kRateScale, destAmount = r.amount;
    if (src.currency != dst.currency) {
        if (!r.exchangeRateMicro)
            throw ValidationError("Accounts use different currencies (" + src.currency + " -> " + dst.currency + "): an explicit exchange rate is required");
        if (*r.exchangeRateMicro <= 0 || *r.exchangeRateMicro > money::kMaxRateMicro) throw ValidationError("Exchange rate is out of range");
        rate = *r.exchangeRateMicro;
        destAmount = money::convert(r.amount, rate);
        if (destAmount <= 0) throw ValidationError("Amount is too small to convert at this rate");
    } else if (r.exchangeRateMicro && *r.exchangeRateMicro != money::kRateScale) {
        throw ValidationError("Both accounts use " + src.currency + "; an exchange rate does not apply");
    }
    ValidationService::positiveAmount(destAmount);

    db_.execute(
        "INSERT INTO transfers(user_id,source_account_id,destination_account_id,source_amount,destination_amount,"
        "source_currency,destination_currency,exchange_rate_micro,description,transfer_date) VALUES(?,?,?,?,?,?,?,?,?,?)",
        {userId, src.id, dst.id, r.amount, destAmount, src.currency, dst.currency, rate, desc, r.date});
    const int64_t id = db_.lastInsertId();

    const char* ins =
        "INSERT INTO transactions(user_id,account_id,transfer_id,transaction_type,amount,currency,description,transaction_date,payment_method) "
        "VALUES(?,?,?,?,?,?,?,?,'Other')";
    db_.execute(ins, {userId, src.id, id, "TRANSFER_OUT", r.amount, src.currency, desc, r.date});
    if (injector_) injector_();
    db_.execute(ins, {userId, dst.id, id, "TRANSFER_IN", destAmount, dst.currency, desc, r.date});

    accounts_.assertFundsInvariant(userId, src.id);  // destination only gains, so only the source can breach
    tx.commit();
    return id;
}

void TransferManager::reverse(int64_t userId, int64_t transferId) {
    auto tx = db_.beginTransaction();
    const TransferView v = get(userId, transferId);
    db_.execute("DELETE FROM transactions WHERE transfer_id=? AND user_id=?", {transferId, userId});
    db_.execute("DELETE FROM transfers WHERE transfer_id=? AND user_id=?", {transferId, userId});
    accounts_.assertFundsInvariant(userId, v.transfer.sourceAccountId);
    accounts_.assertFundsInvariant(userId, v.transfer.destinationAccountId);
    tx.commit();
}

TransferView TransferManager::get(int64_t userId, int64_t transferId) {
    auto st = db_.prepare(std::string(kSelect) + "WHERE f.transfer_id=? AND f.user_id=?", {transferId, userId});
    if (!st.step()) throw NotFoundError("Transfer " + std::to_string(transferId) + " not found");
    return read(st);
}

std::vector<TransferView> TransferManager::search(int64_t userId, const TransferFilter& f) {
    std::string sql = std::string(kSelect) + "WHERE f.user_id=?";
    std::vector<Param> p{userId};
    if (f.accountId) {
        sql += " AND (f.source_account_id=? OR f.destination_account_id=?)";
        p.emplace_back(*f.accountId);
        p.emplace_back(*f.accountId);
    }
    if (f.dateFrom) { sql += " AND f.transfer_date>=?"; p.emplace_back(*f.dateFrom); }
    if (f.dateTo) { sql += " AND f.transfer_date<=?"; p.emplace_back(*f.dateTo); }
    if (f.keyword && !ValidationService::trim(*f.keyword).empty()) {
        const std::string kw = ValidationService::trim(*f.keyword);
        const std::string like = DatabaseManager::escapeLike(kw);
        sql += " AND (f.description LIKE ? ESCAPE '\\' OR s.account_name LIKE ? ESCAPE '\\' OR d.account_name LIKE ? ESCAPE '\\'";
        for (int i = 0; i < 3; ++i) p.emplace_back(like);
        if (auto amt = money::parse(kw)) {
            sql += " OR f.source_amount=? OR f.destination_amount=?";
            p.emplace_back(*amt);
            p.emplace_back(*amt);
        }
        sql += ")";
    }
    sql += f.oldestFirst ? " ORDER BY f.transfer_date ASC, f.transfer_id ASC" : " ORDER BY f.transfer_date DESC, f.transfer_id DESC";
    std::vector<TransferView> out;
    auto st = db_.prepare(sql, p);
    while (st.step()) out.push_back(read(st));
    return out;
}

}  // namespace et
