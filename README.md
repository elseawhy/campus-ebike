# Campus E-Bike Rental System

A keyboard-driven C++17 Command-Line Interface (CLI) application backed by MariaDB for managing campus e-bike rentals, fleet maintenance, user accounts, pricing history, and operational analytics.

---

## Features

- **Role-Based Access Control (RBAC):** Supports four roles—**Admin**, **Staff**, **Student**, and **Non-Student**—with salted SHA-256 password hashing and live session/role verification.
- **Fleet, Charging & Repair Workflows:** Manage bike models, docking locations, batch bike insertion (chunked in groups of 500), battery charging queues, repair tickets with cost tracking, and stolen/disposed bike states guarded by transactional station capacity locks.
- **Atomic Rentals & Dynamic Pricing:** Enforces one active rental per user, snapshots the active `RateID` and student `DiscountID` at checkout, computes exact integer-cent fees, supports temporal rate/discount history versioning, and enforces stolen-bike threshold auto-bans (respecting Staff/Admin privilege rules).
- **Interactive CLI & Paginated Listings:** Raw-mode arrow-key navigation with direct `1`–`9` menu selection, live case-insensitive search (`S`), quick hotkeys (`A`/`D`/`Enter`/`Esc` back & confirmed logout), and automatic numeric-prompt fallback in non-interactive terminals.
- **Terminal Analytics Dashboard:** Displays ANSI color-coded financial trend charts, top bike model rankings, fleet health, and user demographics across four windows (**All-Time**, **Today**, **7 Days**, and **30 Days**).

---

## Prerequisites

- **MariaDB Server** (local or remote instance, running and accessible with a user allowed to create databases/tables)

### Linux

- `g++` with **C++17** support
- `make`
- **MySQL++** (`mysql++`) and **MariaDB / MySQL C connector** development headers and libraries

Example install commands:

- **Arch Linux:**
  ```bash
  sudo pacman -S gcc make mariadb mariadb-libs mysql++
  ```
- **Ubuntu / Debian:**
  ```bash
  sudo apt install g++ make mariadb-server libmariadb-dev libmysql++-dev
  ```
- **Fedora:**
  ```bash
  sudo dnf install gcc-c++ make mariadb-server mariadb-connector-c-devel mysql++-devel
  ```

### Windows

- **Visual Studio 2022** with the **Desktop development with C++** workload (`v143` toolset, `x64` target)
- Required `mysql++` and `libmariadb` headers, import libraries, and runtime DLLs are already bundled in [`deps/`](deps/README.md).

---

## How to Compile

### Linux

From the repository root:

```bash
# Build the release binary (./campus_ebike)
make

# Build and immediately run
make run

# Remove object files and compiled binary
make clean
```

### Windows

1. Open `campus-ebike.sln` in Visual Studio.
2. Select platform **`x64`** and configuration **`Release`** (or **`Debug`**).
3. Press **Ctrl+Shift+B** (or **Build → Build Solution**).
4. A post-build event automatically copies `deps/bin/x64/*.dll` next to the generated executable so no DLL setup is required.

---

## Configuration & First-Boot Setup

On the first launch (when `settings.ini` is missing), the application launches an interactive setup wizard prompting for your MariaDB host, port, database name, username, and password (press `Enter` to accept defaults). It then automatically:

1. Writes `settings.ini` (gitignored so local credentials are never committed).
2. Creates the database (`campus_ebike_db` by default, `utf8mb4` / `utf8mb4_unicode_ci`).
3. Creates all 8 InnoDB tables (`LOCATION`, `MODEL`, `USER`, `RATE_HISTORY`, `BIKE`, `DISCOUNT_HISTORY`, `RENTAL`, `REPAIR`) and applies incremental `RENTAL` schema migrations if needed.
4. Seeds the initial **40.00%** student discount in `DISCOUNT_HISTORY`.
5. Creates the default **Admin** account (`admin` / `admin123`) when the `USER` table is empty.

### Importing the Seeded Database (`campus_ebike_db.sql`)

To pre-populate all 8 tables with demo locations, real e-bike brand models, pricing history, users, rentals, and repairs, import the bundled SQL dump before running the app:

- **Linux / macOS (MariaDB or MySQL CLI):**
  ```bash
  mariadb -u root -p < campus_ebike_db.sql
  # or: mysql -u root -p < campus_ebike_db.sql
  ```
- **Windows (Command Prompt / XAMPP / MySQL Workbench):**
  Open `campus_ebike_db.sql` in MySQL Workbench or phpMyAdmin and execute it, or run:
  ```cmd
  mysql -u root -p < campus_ebike_db.sql
  ```

### Sample `settings.ini`

You can also create `settings.ini` manually next to the executable (replace the password placeholder with your own database password):

```ini
# Campus E-Bike Rental System Settings

[database]
host = localhost
port = 3306
database = campus_ebike_db
username = root
password = your_database_password

[application]
# Number of items per page in tabular listings (1 to 100)
page_size = 10
# Minimum active rental hours before a bike can be marked stolen (1 to 168)
stolen_hours = 6
```

After setup, administrators can update these values directly in-app under **System Settings** (database changes require a restart to apply).

---

## How to Run

Make sure your MariaDB service is running (on Linux, e.g. `sudo systemctl start mariadb`).

### Linux

```bash
./campus_ebike
```

Or build and launch in one step:

```bash
make run
```

### Windows

Run from Visual Studio (**F5** / **Ctrl+F5**), or execute the built binary directly from the output folder:

```cmd
x64\Release\campus-ebike.exe
```

### Keyboard Controls

| Key | Action |
| :--- | :--- |
| `↑` / `↓` / `←` / `→` | Navigate menus, pages, or table rows |
| `1`–`9` | Directly select numbered menu options 1–9 |
| `Enter` | Select highlighted option or record |
| `S` | Case-insensitive search in paginated listings |
| `A` | Add a new record (when available) |
| `D` | Delete / dispose highlighted record (when available) |
| `Esc` | Clear active search, go back / cancel, confirm logout, or exit |

In non-interactive terminals where raw mode is unavailable, menus and tables automatically fall back to numbered text prompts.

---

## Test / Demo Account Credentials

The **Admin** account below is created automatically on a fresh, empty database. The other three accounts are intended for seeded demo databases.

| Role | Username | Password | Notes |
| :--- | :--- | :--- | :--- |
| Admin | `admin` | `admin123` | Auto-created on fresh DB; full fleet, user, rental, analytics, and settings access |
| Staff | `staff` | `staff123` | Seeded demo account; charging, repair tickets, bike and rental management |
| Student | `nurul11` | `student123` | Seeded demo account; bike rental with student discount pricing |
| Non-Student | `john` | `user123` | Seeded demo account; standard-rate bike rental |

> Change or remove default/demo passwords before deploying outside local testing.

---

## Project Structure

```text
campus-ebike/
├── Makefile                    # Linux g++ build configuration (C++17)
├── campus-ebike.sln            # Visual Studio solution
├── campus-ebike.vcxproj        # Visual Studio project file
├── campus_ebike_db.sql         # Portable MariaDB/MySQL schema + seeded demo data
├── deps/                       # Bundled Windows headers, libs, and DLLs (see deps/README.md)
└── src/
    ├── main.cpp                # Application entry point & top-level exception boundary
    ├── Database.h / .cpp       # MariaDB connection, schema init, migrations & query templates
    ├── Query.h                 # Consolidated SQL queries, pricing fragments & guards
    ├── Settings.h / .cpp       # Load/save settings.ini and input validation
    ├── UI.h / .cpp             # Login flow, role-based main menu & System Settings
    ├── Util.h / .cpp           # Raw-mode menus, pagination, formatting & runQuery/verifySession
    ├── UserManagement.h / .cpp # Registration, profile editing, validation & soft-delete
    ├── RentalManagement.h/.cpp # Checkout, return, stolen auto-ban & integer-cent billing
    ├── Report.h / .cpp         # Multi-period analytics aggregation & ANSI chart rendering
    └── bike/
        ├── BikeManagement.h    # Shared bike module interface & state display lookup
        ├── Bike.cpp            # Bike dashboard, listing, batch insert, move & dispose
        ├── BikeCatalog.cpp     # Model, rate history & docking location management
        └── BikeMaintenance.cpp # Low-battery charging hub & repair ticket workflow
```
