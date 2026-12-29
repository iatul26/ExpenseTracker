# Architecture

| Layer | Classes | Responsibility |
|---|---|---|
| UI | `Menu` | Console I/O only. Replaceable by Qt. |
| Composition | `ExpenseTracker` | Owns the DB and wires all dependencies (constructor injection). |
| Business logic | `UserManager`, `AccountManager`, `CategoryManager`, `TransactionManager`, `TransferManager`, `BudgetManager`, `ReportGenerator` | Validate, enforce financial rules, run SQL inside DB transactions. |
| Services | `AuthenticationService` (Argon2id), `ValidationService`, `SessionManager`, `CurrencyService` | Cross-cutting helpers. |
| Data access | `DatabaseManager`, `Statement`, `DatabaseManager::Transaction` | RAII over sqlite3; prepared statements only; nested transactions via SAVEPOINT. |
| Models | `User`, `Account`, `Category`, `Transaction(View/Input/Filter)`, `Transfer`, `Budget` | Plain data. |
| Util | `Money`, `DateUtil`, `Errors` | Integer money parsing/formatting, date validation, exception hierarchy. |

## Error model
`AppError` -> `ValidationError` (bad input), `AuthError`, `NotFoundError` (missing *or not owned*), `BusinessRuleError` (insufficient funds, inactive account, ...), `DatabaseError`. The UI catches `AppError` and prints the message; anything else is reported as unexpected.

## Financial write path (income/expense example)
1. `beginTransaction()` (BEGIN IMMEDIATE, or SAVEPOINT when nested)
2. load account via `user_id`-scoped query -> `NotFoundError` if not owned
3. validate active account, amount > 0, date, category type, payment method
4. INSERT/UPDATE/DELETE ledger row
5. `assertFundsInvariant()` for every affected account: derive balance from ledger; throw if below `-credit_limit`
6. `commit()`; any exception destroys the guard -> rollback

Because balances are derived, "reverse the old effect and apply the new one" for edits/deletes is inherent and cannot get out of sync.

## Extending
- New currency: add an exchange rate (UI) - no code change.
- New report: add a method to `ReportGenerator`; reuse `aggregate()` for currency folding.
- GUI: instantiate `ExpenseTracker(dbPath)` and call managers; `SessionManager` supplies the user id.
