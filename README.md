# Hospital Management System

A terminal-based hospital management application written in **C** with an **SQLite (SQL)** database.
It centralises patient registration, doctor management, appointment scheduling and medical records,
and includes a live **dashboard** for day-to-day hospital administration.

## Features
- **Dashboard** – patient/doctor/appointment counts, status chart, today's schedule, doctor workload, recent registrations
- **Patients** – register, list, search (name/phone), delete
- **Doctors** – add, list, delete
- **Appointments** – book, list, today's view, mark Completed/Cancelled
  - Prevents double-booking a doctor at the same date/time (enforced in SQL with a unique partial index)
- **Medical records** – add diagnosis/prescription/notes and view a patient's full history
- **Data integrity** – foreign keys, `CHECK` constraints, unique phone numbers, validated input, prepared statements (no SQL injection)

## Project structure
```
hospital-management-system/
├── src/main.c          # application (UI + database logic)
├── sql/schema.sql      # tables, constraints, indexes
├── sql/sample_data.sql # demo data (loaded from menu option 6)
├── Makefile
└── README.md
```

## Database design
| Table | Purpose |
|---|---|
| `patients` | demographics, unique phone |
| `doctors` | specialization, fee |
| `appointments` | links patient + doctor, date/time, status |
| `medical_records` | diagnosis, prescription, notes per visit |

## Build & run
Requires `gcc`, `make` and the SQLite development library.

```bash
# Ubuntu/Debian
sudo apt install build-essential libsqlite3-dev
# macOS
brew install sqlite
# Windows: use MSYS2/MinGW -> pacman -S mingw-w64-ucrt-x86_64-sqlite3

make
./hms          # run from the project folder
```
The database file `hospital.db` is created automatically on first run.
Choose **6. Load demo data** on an empty database to try the dashboard with sample records.
If you run the program from another directory, set `HMS_SQL_DIR` to the path of the `sql` folder.

## Concepts demonstrated
C (structured programming, input validation), SQL (DDL, joins, aggregates, constraints, indexes), SQLite C API (prepared statements, parameter binding).

## Possible improvements
Billing module, user login/roles, report export (CSV), GUI front-end.
