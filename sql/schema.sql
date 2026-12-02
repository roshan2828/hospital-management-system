PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS patients (
    patient_id  INTEGER PRIMARY KEY AUTOINCREMENT,
    name        TEXT NOT NULL,
    age         INTEGER NOT NULL CHECK (age BETWEEN 0 AND 130),
    gender      TEXT NOT NULL CHECK (gender IN ('M','F','O')),
    phone       TEXT NOT NULL UNIQUE,
    address     TEXT,
    created_at  TEXT NOT NULL DEFAULT (datetime('now','localtime'))
);

CREATE TABLE IF NOT EXISTS doctors (
    doctor_id      INTEGER PRIMARY KEY AUTOINCREMENT,
    name           TEXT NOT NULL,
    specialization TEXT NOT NULL,
    phone          TEXT NOT NULL UNIQUE,
    fee            REAL NOT NULL DEFAULT 0 CHECK (fee >= 0)
);

CREATE TABLE IF NOT EXISTS appointments (
    appointment_id INTEGER PRIMARY KEY AUTOINCREMENT,
    patient_id     INTEGER NOT NULL REFERENCES patients(patient_id) ON DELETE CASCADE,
    doctor_id      INTEGER NOT NULL REFERENCES doctors(doctor_id)  ON DELETE CASCADE,
    appt_date      TEXT NOT NULL,
    appt_time      TEXT NOT NULL,
    reason         TEXT,
    status         TEXT NOT NULL DEFAULT 'Scheduled'
                   CHECK (status IN ('Scheduled','Completed','Cancelled'))
);

CREATE UNIQUE INDEX IF NOT EXISTS idx_doctor_slot
    ON appointments(doctor_id, appt_date, appt_time)
    WHERE status = 'Scheduled';

CREATE TABLE IF NOT EXISTS medical_records (
    record_id    INTEGER PRIMARY KEY AUTOINCREMENT,
    patient_id   INTEGER NOT NULL REFERENCES patients(patient_id) ON DELETE CASCADE,
    doctor_id    INTEGER REFERENCES doctors(doctor_id) ON DELETE SET NULL,
    diagnosis    TEXT NOT NULL,
    prescription TEXT,
    notes        TEXT,
    visit_date   TEXT NOT NULL DEFAULT (date('now','localtime'))
);
