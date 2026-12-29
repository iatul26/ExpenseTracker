# Database design

Source of truth: `database/schema.sql` (idempotent; applied on every start; `application_settings.schema_version = 1`).
Money = INTEGER minor units. Dates = `YYYY-MM-DD` text (CHECK-constrained). Timestamps = UTC `datetime('now')`.
`PRAGMA foreign_keys=ON`, WAL journal (file databases), `busy_timeout=5000` are set on every connection.

| Table | Purpose / key constraints |
|---|---|
| `users` | unique case-insensitive `username` and `email`; `password_hash` is an Argon2id string |
| `sessions` | hashed token, expiry; deleted on logout, purged at start when expired |
| `accounts` | `UNIQUE(user_id, account_name)`; `credit_limit >= 0`; partial unique index => **at most one default per user**; `CHECK(is_default=0 OR is_active=1)`; `UNIQUE(account_id,user_id)` is the parent key for composite FKs |
| `categories` | `UNIQUE(user_id, name, type)`; type INCOME/EXPENSE |
| `transfers` | source/destination amounts + currencies + `exchange_rate_micro`; `CHECK(source <> destination)`; composite FKs to accounts |
| `transactions` | the **ledger**. Types INCOME, EXPENSE, TRANSFER_IN, TRANSFER_OUT; `amount > 0`; CHECK ties types to category/transfer presence; composite FKs `(account_id,user_id)`, `(category_id,user_id)`, `(transfer_id,user_id)` |
| `budgets` | optional account/category; unique per scope+month+year+currency via expression index |
| `exchange_rates` | `rate_micro` = rate x 1,000,000 |
| `payment_methods`, `application_settings` | lookup / config |

Balance of an account (never stored):
```sql
opening_balance + COALESCE(SUM(CASE WHEN transaction_type IN ('INCOME','TRANSFER_IN') THEN amount ELSE -amount END), 0)
```
Indexes: `(user_id, transaction_date)`, `(account_id, transaction_date)`, `(category_id)`, `(user_id, transaction_type, transaction_date)`, `(transfer_id)`, plus per-user indexes on accounts, categories, budgets, transfers.
