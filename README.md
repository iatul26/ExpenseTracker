# Expense Tracker

A C++17 console application for managing personal income, expenses, accounts, transfers, budgets, and financial reports. The project keeps the console interface separate from its business logic and stores data locally in SQLite.

## Features

- User registration, login, profile and password updates, Argon2id password hashing, expiring sessions, and in-memory login throttling.
- Multiple accounts per user, including cash, bank, wallet, and credit-card accounts; optional overdraft or credit limits.
- Categorized income and expense entries with payment methods, search, filtering, sorting, and editing.
- Atomic transfers between accounts, including cross-currency transfers using an explicitly stored exchange rate.
- Monthly overall, account, and category budgets with utilization alerts.
- Dashboard and reports for date ranges, accounts, categories, balances, statements, savings, and budgets.
- Integer minor-unit money calculations (paise for INR); balances are derived from the ledger instead of cached.

## Requirements

- CMake 3.16 or newer.
- A C++17 compiler: GCC 9+, Clang 10+, or MSVC 2019+.
- SQLite 3 development files and libsodium.

Install dependencies with your platform's package manager:

| Platform | Dependencies |
| --- | --- |
| Ubuntu/Debian | `sudo apt install build-essential cmake libsqlite3-dev libsodium-dev` |
| macOS | `brew install cmake sqlite libsodium` |
| Windows with MSYS2/MinGW | `pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-sqlite3 mingw-w64-x86_64-libsodium` |
| Windows with MSVC | Install SQLite and libsodium through vcpkg: `vcpkg install sqlite3 libsodium` |

For an MSVC/vcpkg build, configure CMake with the vcpkg toolchain file:

```powershell
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake"
```

## Build and test

From the project root, configure and build:

```sh
cmake -S . -B build
cmake --build build
```

Run the test suite with either command:

```sh
ctest --test-dir build --output-on-failure
# or run the test executable directly:
./build/expense_tracker_tests
```

On Windows/MSVC, build the Release configuration and run tests with CTest:

```powershell
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Run

The application creates or opens `expense_tracker.db` in the current working directory by default:

```sh
./build/expense_tracker
```

Choose another database file by passing its path as the first argument, or set `ET_DB_PATH`. A command-line path takes precedence over the environment variable.

```sh
./build/expense_tracker ./data/personal-finances.db
# Alternatively:
ET_DB_PATH=./data/personal-finances.db ./build/expense_tracker
```

On Windows/MSVC, the executable is typically `build\Release\expense_tracker.exe`:

```powershell
.\build\Release\expense_tracker.exe .\data\personal-finances.db
```

Register a user when prompted, then create or use the accounts and categories in the menus. Amounts accept up to two decimal places; dates use `YYYY-MM-DD`.

## Data and safety

- The SQLite database contains personal financial records and password hashes. Passwords are hashed with Argon2id, but the database itself is **not encrypted**. Protect the database file and any backups as sensitive data.
- The default database path is relative to the directory from which the program is launched. Use `ET_DB_PATH` or the path argument when you want to keep data elsewhere.
- The schema is applied idempotently at startup. File-backed databases use SQLite WAL journaling; close the application before manually copying the database for a backup.
- `.gitignore` excludes `*.db`, `*.db-wal`, and `*.db-shm`. Keep local database files and backups out of source control; inspect `git status` before publishing.
- Each user's records are scoped by the managers and protected by database foreign-key constraints. Account balances are calculated from opening balances and ledger entries; financial mutations run in database transactions.
- A credit-card account has a negative balance when money is owed. Transfers are not income or expenses, and different currencies are not combined without a stored exchange rate.

This is a local console application, not a hosted or multi-user network service. Login throttling is in memory and resets when the process restarts. Only one app instance per database file is the supported mode. Currency amounts currently assume two decimal places, exchange rates do not triangulate through a third currency, and transfers cannot be edited (reverse and recreate one instead).

## Project structure

```text
cmake/       CMake-generated schema header template
database/    SQLite schema
docs/        Architecture, database design, and user guide
include/     Public headers grouped by application layer
src/         Application, business logic, data access, and console UI
tests/       Built-in test framework and module tests
```

## Documentation

- [User guide](docs/user_guide.md) — workflows for accounts, transactions, transfers, budgets, and reports.
- [Architecture](docs/architecture.md) — application layers, error handling, and financial write paths.
- [Database design](docs/database_design.md) — schema, constraints, indexes, and ledger balance calculation.
