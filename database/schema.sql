-- Personal Expense Tracker schema (SQLite 3). Idempotent: safe to run on every start.
-- Money is stored as INTEGER minor units (paise for INR). Dates are ISO text (YYYY-MM-DD).
-- Account balance is NOT stored: it is derived from opening_balance + the transactions ledger.
-- Foreign keys are composite (id, user_id) so the database itself rejects cross-user references.

CREATE TABLE IF NOT EXISTS users (
    user_id        INTEGER PRIMARY KEY AUTOINCREMENT,
    full_name      TEXT NOT NULL CHECK (length(trim(full_name)) > 0),
    username       TEXT NOT NULL UNIQUE COLLATE NOCASE CHECK (length(username) BETWEEN 3 AND 32),
    email          TEXT NOT NULL UNIQUE COLLATE NOCASE,
    password_hash  TEXT NOT NULL,
    created_at     TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE IF NOT EXISTS sessions (
    session_id   INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id      INTEGER NOT NULL REFERENCES users(user_id) ON DELETE CASCADE,
    token_hash   TEXT NOT NULL UNIQUE,
    created_at   TEXT NOT NULL DEFAULT (datetime('now')),
    expires_at   TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS accounts (
    account_id      INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id         INTEGER NOT NULL REFERENCES users(user_id),
    account_name    TEXT NOT NULL COLLATE NOCASE CHECK (length(trim(account_name)) > 0),
    account_type    TEXT NOT NULL CHECK (account_type IN
                    ('CASH','SAVINGS','BANK','CURRENT','DIGITAL_WALLET','CREDIT_CARD','OTHER')),
    opening_balance INTEGER NOT NULL DEFAULT 0,
    currency        TEXT NOT NULL DEFAULT 'INR' CHECK (length(currency) = 3),
    description     TEXT NOT NULL DEFAULT '',
    credit_limit    INTEGER NOT NULL DEFAULT 0 CHECK (credit_limit >= 0),  -- allowed overdraft / card limit
    created_at      TEXT NOT NULL DEFAULT (datetime('now')),
    is_active       INTEGER NOT NULL DEFAULT 1 CHECK (is_active IN (0,1)),
    is_default      INTEGER NOT NULL DEFAULT 0 CHECK (is_default IN (0,1)),
    CHECK (is_default = 0 OR is_active = 1),
    UNIQUE (user_id, account_name),
    UNIQUE (account_id, user_id)
);
-- At most one default account per user.
CREATE UNIQUE INDEX IF NOT EXISTS ux_accounts_one_default ON accounts(user_id) WHERE is_default = 1;

CREATE TABLE IF NOT EXISTS categories (
    category_id    INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id        INTEGER NOT NULL REFERENCES users(user_id),
    category_name  TEXT NOT NULL COLLATE NOCASE CHECK (length(trim(category_name)) > 0),
    category_type  TEXT NOT NULL CHECK (category_type IN ('INCOME','EXPENSE')),
    description    TEXT NOT NULL DEFAULT '',
    created_at     TEXT NOT NULL DEFAULT (datetime('now')),
    UNIQUE (user_id, category_name, category_type),
    UNIQUE (category_id, user_id)
);

CREATE TABLE IF NOT EXISTS transfers (
    transfer_id            INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id                INTEGER NOT NULL REFERENCES users(user_id),
    source_account_id      INTEGER NOT NULL,
    destination_account_id INTEGER NOT NULL,
    source_amount          INTEGER NOT NULL CHECK (source_amount > 0),
    destination_amount     INTEGER NOT NULL CHECK (destination_amount > 0),
    source_currency        TEXT NOT NULL,
    destination_currency   TEXT NOT NULL,
    exchange_rate_micro    INTEGER NOT NULL CHECK (exchange_rate_micro > 0),  -- rate * 1,000,000
    description            TEXT NOT NULL DEFAULT '',
    transfer_date          TEXT NOT NULL CHECK (transfer_date GLOB '[0-9][0-9][0-9][0-9]-[0-1][0-9]-[0-3][0-9]'),
    created_at             TEXT NOT NULL DEFAULT (datetime('now')),
    CHECK (source_account_id <> destination_account_id),
    FOREIGN KEY (source_account_id, user_id)      REFERENCES accounts(account_id, user_id),
    FOREIGN KEY (destination_account_id, user_id) REFERENCES accounts(account_id, user_id),
    UNIQUE (transfer_id, user_id)
);

-- The ledger. Income/expense rows carry a category; each transfer produces two rows
-- (TRANSFER_OUT on the source, TRANSFER_IN on the destination) linked by transfer_id.
CREATE TABLE IF NOT EXISTS transactions (
    transaction_id   INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id          INTEGER NOT NULL REFERENCES users(user_id),
    account_id       INTEGER NOT NULL,
    category_id      INTEGER,
    transfer_id      INTEGER,
    transaction_type TEXT NOT NULL CHECK (transaction_type IN ('INCOME','EXPENSE','TRANSFER_IN','TRANSFER_OUT')),
    amount           INTEGER NOT NULL CHECK (amount > 0),
    currency         TEXT NOT NULL,
    description      TEXT NOT NULL DEFAULT '',
    transaction_date TEXT NOT NULL CHECK (transaction_date GLOB '[0-9][0-9][0-9][0-9]-[0-1][0-9]-[0-3][0-9]'),
    payment_method   TEXT NOT NULL DEFAULT 'Other',
    created_at       TEXT NOT NULL DEFAULT (datetime('now')),
    updated_at       TEXT NOT NULL DEFAULT (datetime('now')),
    CHECK ((transaction_type IN ('INCOME','EXPENSE') AND category_id IS NOT NULL AND transfer_id IS NULL)
        OR (transaction_type IN ('TRANSFER_IN','TRANSFER_OUT') AND category_id IS NULL AND transfer_id IS NOT NULL)),
    FOREIGN KEY (account_id, user_id)  REFERENCES accounts(account_id, user_id),
    FOREIGN KEY (category_id, user_id) REFERENCES categories(category_id, user_id),
    FOREIGN KEY (transfer_id, user_id) REFERENCES transfers(transfer_id, user_id)
);

CREATE TABLE IF NOT EXISTS budgets (
    budget_id     INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id       INTEGER NOT NULL REFERENCES users(user_id),
    account_id    INTEGER,
    category_id   INTEGER,
    budget_amount INTEGER NOT NULL CHECK (budget_amount > 0),
    currency      TEXT NOT NULL,
    month         INTEGER NOT NULL CHECK (month BETWEEN 1 AND 12),
    year          INTEGER NOT NULL CHECK (year BETWEEN 1900 AND 2200),
    created_at    TEXT NOT NULL DEFAULT (datetime('now')),
    FOREIGN KEY (account_id, user_id)  REFERENCES accounts(account_id, user_id),
    FOREIGN KEY (category_id, user_id) REFERENCES categories(category_id, user_id)
);
CREATE UNIQUE INDEX IF NOT EXISTS ux_budget_scope
    ON budgets(user_id, COALESCE(account_id,0), COALESCE(category_id,0), month, year, currency);

CREATE TABLE IF NOT EXISTS exchange_rates (
    from_currency TEXT NOT NULL,
    to_currency   TEXT NOT NULL,
    rate_micro    INTEGER NOT NULL CHECK (rate_micro > 0),   -- 1 from = rate_micro/1e6 to
    updated_at    TEXT NOT NULL DEFAULT (datetime('now')),
    PRIMARY KEY (from_currency, to_currency),
    CHECK (from_currency <> to_currency)
);

CREATE TABLE IF NOT EXISTS payment_methods (
    name TEXT PRIMARY KEY COLLATE NOCASE
);
INSERT OR IGNORE INTO payment_methods(name) VALUES
    ('Cash'),('Debit Card'),('Credit Card'),('UPI'),('Net Banking'),('Cheque'),('Wallet'),('Other');

CREATE TABLE IF NOT EXISTS application_settings (
    key   TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
INSERT OR IGNORE INTO application_settings(key, value) VALUES ('schema_version','1'), ('base_currency','INR');

CREATE INDEX IF NOT EXISTS ix_tx_user_date     ON transactions(user_id, transaction_date);
CREATE INDEX IF NOT EXISTS ix_tx_account_date  ON transactions(account_id, transaction_date);
CREATE INDEX IF NOT EXISTS ix_tx_category      ON transactions(category_id);
CREATE INDEX IF NOT EXISTS ix_tx_user_type_dt  ON transactions(user_id, transaction_type, transaction_date);
CREATE INDEX IF NOT EXISTS ix_tx_transfer      ON transactions(transfer_id);
CREATE INDEX IF NOT EXISTS ix_transfers_user   ON transfers(user_id, transfer_date);
CREATE INDEX IF NOT EXISTS ix_accounts_user    ON accounts(user_id);
CREATE INDEX IF NOT EXISTS ix_categories_user  ON categories(user_id, category_type);
CREATE INDEX IF NOT EXISTS ix_budgets_user_per ON budgets(user_id, year, month);
CREATE INDEX IF NOT EXISTS ix_sessions_expiry  ON sessions(expires_at);
