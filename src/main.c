/*
 * Hospital Management System
 * Language : C (C99)      Database : SQLite (SQL)
 *
 * Modules  : Dashboard, Patients, Doctors, Appointments, Medical Records
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sqlite3.h>

#define DB_FILE     "hospital.db"
#define SQL_DIR_ENV "HMS_SQL_DIR"
#define LINE_MAX_IN 256

static sqlite3 *db = NULL;

/* ------------------------------------------------------------------ */
/* Input helpers                                                       */
/* ------------------------------------------------------------------ */
static void trim(char *s) {
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
}

/* Reads a line. Returns 0 on EOF. */
static int read_line(const char *prompt, char *buf, size_t size) {
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, (int)size, stdin)) return 0;
    if (!strchr(buf, '\n')) {            /* discard overlong input */
        int c;
        while ((c = getchar()) != '\n' && c != EOF) {}
    }
    trim(buf);
    return 1;
}

/* Required (or optional) text field. */
static int ask_text(const char *label, char *out, size_t size, int required) {
    char prompt[96];
    snprintf(prompt, sizeof prompt, "  %s%s: ", label, required ? "" : " (optional)");
    for (;;) {
        if (!read_line(prompt, out, size)) return 0;
        if (out[0] || !required) return 1;
        printf("  ! This field is required.\n");
    }
}

static int ask_int(const char *label, int min, int max, int *out) {
    char prompt[96], buf[LINE_MAX_IN], *end;
    snprintf(prompt, sizeof prompt, "  %s: ", label);
    for (;;) {
        if (!read_line(prompt, buf, sizeof buf)) return 0;
        long v = strtol(buf, &end, 10);
        if (buf[0] && *end == '\0' && v >= min && v <= max) { *out = (int)v; return 1; }
        printf("  ! Enter a number between %d and %d.\n", min, max);
    }
}

static int ask_double(const char *label, double *out) {
    char prompt[96], buf[LINE_MAX_IN], *end;
    snprintf(prompt, sizeof prompt, "  %s: ", label);
    for (;;) {
        if (!read_line(prompt, buf, sizeof buf)) return 0;
        double v = strtod(buf, &end);
        if (buf[0] && *end == '\0' && v >= 0) { *out = v; return 1; }
        printf("  ! Enter a non-negative number.\n");
    }
}

static int valid_date(const char *s) {          /* YYYY-MM-DD */
    int y, m, d;
    if (strlen(s) != 10 || sscanf(s, "%4d-%2d-%2d", &y, &m, &d) != 3) return 0;
    if (s[4] != '-' || s[7] != '-') return 0;
    static const int dim[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1) return 0;
    int max = dim[m - 1] + (m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0));
    return d <= max;
}

static int valid_time(const char *s) {          /* HH:MM */
    int h, m;
    if (strlen(s) != 5 || s[2] != ':' || sscanf(s, "%2d:%2d", &h, &m) != 2) return 0;
    return h >= 0 && h < 24 && m >= 0 && m < 60;
}

static int ask_date(const char *label, char *out, size_t size) {
    for (;;) {
        if (!ask_text(label, out, size, 1)) return 0;
        if (valid_date(out)) return 1;
        printf("  ! Use format YYYY-MM-DD.\n");
    }
}

static int ask_time(const char *label, char *out, size_t size) {
    for (;;) {
        if (!ask_text(label, out, size, 1)) return 0;
        if (valid_time(out)) return 1;
        printf("  ! Use 24-hour format HH:MM.\n");
    }
}

static void pause_screen(void) {
    char b[LINE_MAX_IN];
    read_line("\n  Press Enter to continue...", b, sizeof b);
}

/* ------------------------------------------------------------------ */
/* Database helpers                                                    */
/* ------------------------------------------------------------------ */
static int run_sql(const char *sql) {
    char *err = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) {
        fprintf(stderr, "  ! SQL error: %s\n", err);
        sqlite3_free(err);
        return 0;
    }
    return 1;
}

static int scalar_int(const char *sql) {
    sqlite3_stmt *st;
    int v = 0;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int(st, 0);
    }
    sqlite3_finalize(st);
    return v;
}

static int row_exists(const char *sql, int id) {
    sqlite3_stmt *st;
    int found = 0;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int(st, 1, id);
        found = (sqlite3_step(st) == SQLITE_ROW);
    }
    sqlite3_finalize(st);
    return found;
}

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    if (buf) { size_t r = fread(buf, 1, (size_t)n, f); buf[r] = '\0'; }
    fclose(f);
    return buf;
}

static int run_sql_file(const char *name) {
    const char *dir = getenv(SQL_DIR_ENV);
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir ? dir : "sql", name);
    char *sql = read_file(path);
    if (!sql) {
        fprintf(stderr, "  ! Cannot open %s (run from the project folder or set %s)\n",
                path, SQL_DIR_ENV);
        return 0;
    }
    int ok = run_sql(sql);
    free(sql);
    return ok;
}

/* Prints a prepared statement's result as an aligned table. */
static int print_table(sqlite3_stmt *st, const int *widths) {
    int cols = sqlite3_column_count(st), rows = 0, total = 0;
    for (int i = 0; i < cols; i++) total += widths[i] + 1;

    printf("  ");
    for (int i = 0; i < cols; i++) printf("%-*.*s ", widths[i], widths[i], sqlite3_column_name(st, i));
    printf("\n  ");
    for (int i = 0; i < total; i++) putchar('-');
    putchar('\n');

    while (sqlite3_step(st) == SQLITE_ROW) {
        printf("  ");
        for (int i = 0; i < cols; i++) {
            const unsigned char *t = sqlite3_column_text(st, i);
            printf("%-*.*s ", widths[i], widths[i], t ? (const char *)t : "-");
        }
        putchar('\n');
        rows++;
    }
    if (!rows) printf("  (no records)\n");
    else       printf("\n  %d record(s)\n", rows);
    return rows;
}

static void query_table(const char *sql, const int *widths) {
    sqlite3_stmt *st;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) {
        fprintf(stderr, "  ! %s\n", sqlite3_errmsg(db));
        return;
    }
    print_table(st, widths);
    sqlite3_finalize(st);
}

static void heading(const char *title) {
    printf("\n==============================================================\n");
    printf("  %s\n", title);
    printf("==============================================================\n");
}

/* ------------------------------------------------------------------ */
/* Dashboard                                                           */
/* ------------------------------------------------------------------ */
static void bar(int n, int max) {
    int len = max > 0 ? (n * 30) / max : 0;
    if (n > 0 && len == 0) len = 1;
    for (int i = 0; i < len; i++) putchar('#');
}

static void dashboard(void) {
    heading("DASHBOARD");

    int patients  = scalar_int("SELECT COUNT(*) FROM patients");
    int doctors   = scalar_int("SELECT COUNT(*) FROM doctors");
    int total     = scalar_int("SELECT COUNT(*) FROM appointments");
    int today     = scalar_int("SELECT COUNT(*) FROM appointments "
                               "WHERE appt_date = date('now','localtime') AND status='Scheduled'");
    int upcoming  = scalar_int("SELECT COUNT(*) FROM appointments "
                               "WHERE appt_date > date('now','localtime') AND status='Scheduled'");
    int records   = scalar_int("SELECT COUNT(*) FROM medical_records");

    printf("\n  +------------+------------+------------+------------+------------+\n");
    printf("  |  Patients  |  Doctors   | Appts total| Today      | Upcoming   |\n");
    printf("  +------------+------------+------------+------------+------------+\n");
    printf("  | %10d | %10d | %10d | %10d | %10d |\n", patients, doctors, total, today, upcoming);
    printf("  +------------+------------+------------+------------+------------+\n");
    printf("  Medical records on file: %d\n", records);

    printf("\n  Appointments by status\n");
    sqlite3_stmt *st;
    if (sqlite3_prepare_v2(db,
            "SELECT status, COUNT(*) FROM appointments GROUP BY status ORDER BY status",
            -1, &st, NULL) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            int n = sqlite3_column_int(st, 1);
            printf("  %-10s %3d  ", sqlite3_column_text(st, 0), n);
            bar(n, total);
            putchar('\n');
        }
    }
    sqlite3_finalize(st);

    printf("\n  Today's schedule\n");
    {
        const int w[] = {5, 8, 20, 20, 18};
        query_table(
            "SELECT a.appointment_id AS ID, a.appt_time AS Time, p.name AS Patient, "
            "d.name AS Doctor, a.reason AS Reason "
            "FROM appointments a JOIN patients p USING(patient_id) JOIN doctors d USING(doctor_id) "
            "WHERE a.appt_date = date('now','localtime') AND a.status='Scheduled' "
            "ORDER BY a.appt_time", w);
    }

    printf("\n  Doctor workload (scheduled appointments)\n");
    {
        const int w[] = {20, 18, 10};
        query_table(
            "SELECT d.name AS Doctor, d.specialization AS Specialty, "
            "COUNT(a.appointment_id) AS Booked "
            "FROM doctors d LEFT JOIN appointments a "
            "ON a.doctor_id = d.doctor_id AND a.status='Scheduled' "
            "GROUP BY d.doctor_id ORDER BY Booked DESC", w);
    }

    printf("\n  Recently registered patients\n");
    {
        const int w[] = {5, 20, 5, 12, 20};
        query_table(
            "SELECT patient_id AS ID, name AS Name, age AS Age, phone AS Phone, "
            "created_at AS Registered FROM patients ORDER BY patient_id DESC LIMIT 5", w);
    }
    pause_screen();
}

/* ------------------------------------------------------------------ */
/* Patients                                                            */
/* ------------------------------------------------------------------ */
static void add_patient(void) {
    char name[LINE_MAX_IN], gender[LINE_MAX_IN], phone[LINE_MAX_IN], addr[LINE_MAX_IN];
    int age;
    heading("REGISTER PATIENT");
    if (!ask_text("Full name", name, sizeof name, 1)) return;
    if (!ask_int("Age", 0, 130, &age)) return;
    for (;;) {
        if (!ask_text("Gender (M/F/O)", gender, sizeof gender, 1)) return;
        gender[0] = (char)toupper((unsigned char)gender[0]);
        if (gender[1] == '\0' && strchr("MFO", gender[0])) break;
        printf("  ! Enter M, F or O.\n");
    }
    if (!ask_text("Phone", phone, sizeof phone, 1)) return;
    if (!ask_text("Address", addr, sizeof addr, 0)) return;

    sqlite3_stmt *st;
    sqlite3_prepare_v2(db,
        "INSERT INTO patients(name,age,gender,phone,address) VALUES(?,?,?,?,?)", -1, &st, NULL);
    sqlite3_bind_text(st, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int (st, 2, age);
    sqlite3_bind_text(st, 3, gender, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, phone, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, addr, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) == SQLITE_DONE)
        printf("\n  Patient registered with ID %lld.\n", (long long)sqlite3_last_insert_rowid(db));
    else if (sqlite3_extended_errcode(db) == SQLITE_CONSTRAINT_UNIQUE)
        printf("\n  ! A patient with this phone number already exists.\n");
    else
        printf("\n  ! Could not save: %s\n", sqlite3_errmsg(db));
    sqlite3_finalize(st);
    pause_screen();
}

static void list_patients(const char *filter) {
    static const int w[] = {5, 20, 5, 7, 12, 22};
    sqlite3_stmt *st;
    sqlite3_prepare_v2(db,
        "SELECT patient_id AS ID, name AS Name, age AS Age, gender AS Gender, "
        "phone AS Phone, address AS Address FROM patients "
        "WHERE name LIKE ?1 OR phone LIKE ?1 ORDER BY patient_id", -1, &st, NULL);
    char pat[LINE_MAX_IN + 3];
    snprintf(pat, sizeof pat, "%%%s%%", filter);
    sqlite3_bind_text(st, 1, pat, -1, SQLITE_TRANSIENT);
    print_table(st, w);
    sqlite3_finalize(st);
}

static void search_patients(void) {
    char q[LINE_MAX_IN];
    heading("SEARCH PATIENTS");
    if (!ask_text("Name or phone contains", q, sizeof q, 1)) return;
    list_patients(q);
    pause_screen();
}

static void delete_by_id(const char *title, const char *check_sql, const char *del_sql, const char *label) {
    int id;
    heading(title);
    if (!ask_int(label, 1, 2000000000, &id)) return;
    if (!row_exists(check_sql, id)) { printf("\n  ! ID %d not found.\n", id); pause_screen(); return; }
    char c[LINE_MAX_IN];
    read_line("  Related appointments/records will also be removed. Type YES to confirm: ", c, sizeof c);
    if (strcmp(c, "YES") != 0) { printf("  Cancelled.\n"); pause_screen(); return; }
    sqlite3_stmt *st;
    sqlite3_prepare_v2(db, del_sql, -1, &st, NULL);
    sqlite3_bind_int(st, 1, id);
    printf(sqlite3_step(st) == SQLITE_DONE ? "\n  Deleted.\n" : "\n  ! Delete failed.\n");
    sqlite3_finalize(st);
    pause_screen();
}

static void patient_menu(void) {
    for (;;) {
        int ch;
        heading("PATIENTS");
        printf("  1. Register patient\n  2. List all patients\n  3. Search patients\n"
               "  4. Delete patient\n  0. Back\n");
        if (!ask_int("Choice", 0, 4, &ch) || ch == 0) return;
        switch (ch) {
            case 1: add_patient(); break;
            case 2: heading("ALL PATIENTS"); list_patients(""); pause_screen(); break;
            case 3: search_patients(); break;
            case 4: delete_by_id("DELETE PATIENT",
                        "SELECT 1 FROM patients WHERE patient_id=?",
                        "DELETE FROM patients WHERE patient_id=?", "Patient ID"); break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Doctors                                                             */
/* ------------------------------------------------------------------ */
static void add_doctor(void) {
    char name[LINE_MAX_IN], spec[LINE_MAX_IN], phone[LINE_MAX_IN];
    double fee;
    heading("ADD DOCTOR");
    if (!ask_text("Name", name, sizeof name, 1)) return;
    if (!ask_text("Specialization", spec, sizeof spec, 1)) return;
    if (!ask_text("Phone", phone, sizeof phone, 1)) return;
    if (!ask_double("Consultation fee", &fee)) return;

    sqlite3_stmt *st;
    sqlite3_prepare_v2(db,
        "INSERT INTO doctors(name,specialization,phone,fee) VALUES(?,?,?,?)", -1, &st, NULL);
    sqlite3_bind_text  (st, 1, name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text  (st, 2, spec, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text  (st, 3, phone, -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(st, 4, fee);
    if (sqlite3_step(st) == SQLITE_DONE)
        printf("\n  Doctor added with ID %lld.\n", (long long)sqlite3_last_insert_rowid(db));
    else if (sqlite3_extended_errcode(db) == SQLITE_CONSTRAINT_UNIQUE)
        printf("\n  ! A doctor with this phone number already exists.\n");
    else
        printf("\n  ! Could not save: %s\n", sqlite3_errmsg(db));
    sqlite3_finalize(st);
    pause_screen();
}

static void list_doctors(void) {
    static const int w[] = {5, 22, 18, 12, 8};
    query_table("SELECT doctor_id AS ID, name AS Name, specialization AS Specialty, "
                "phone AS Phone, fee AS Fee FROM doctors ORDER BY doctor_id", w);
}

static void doctor_menu(void) {
    for (;;) {
        int ch;
        heading("DOCTORS");
        printf("  1. Add doctor\n  2. List doctors\n  3. Delete doctor\n  0. Back\n");
        if (!ask_int("Choice", 0, 3, &ch) || ch == 0) return;
        switch (ch) {
            case 1: add_doctor(); break;
            case 2: heading("ALL DOCTORS"); list_doctors(); pause_screen(); break;
            case 3: delete_by_id("DELETE DOCTOR",
                        "SELECT 1 FROM doctors WHERE doctor_id=?",
                        "DELETE FROM doctors WHERE doctor_id=?", "Doctor ID"); break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Appointments                                                        */
/* ------------------------------------------------------------------ */
static void book_appointment(void) {
    int pid, did;
    char date[LINE_MAX_IN], tm[LINE_MAX_IN], reason[LINE_MAX_IN];
    heading("BOOK APPOINTMENT");
    if (!ask_int("Patient ID", 1, 2000000000, &pid)) return;
    if (!row_exists("SELECT 1 FROM patients WHERE patient_id=?", pid)) {
        printf("\n  ! Patient not found.\n"); pause_screen(); return;
    }
    list_doctors();
    if (!ask_int("Doctor ID", 1, 2000000000, &did)) return;
    if (!row_exists("SELECT 1 FROM doctors WHERE doctor_id=?", did)) {
        printf("\n  ! Doctor not found.\n"); pause_screen(); return;
    }
    if (!ask_date("Date (YYYY-MM-DD)", date, sizeof date)) return;
    if (!ask_time("Time (HH:MM)", tm, sizeof tm)) return;
    if (!ask_text("Reason", reason, sizeof reason, 0)) return;

    sqlite3_stmt *st;
    sqlite3_prepare_v2(db,
        "INSERT INTO appointments(patient_id,doctor_id,appt_date,appt_time,reason) "
        "VALUES(?,?,?,?,?)", -1, &st, NULL);
    sqlite3_bind_int (st, 1, pid);
    sqlite3_bind_int (st, 2, did);
    sqlite3_bind_text(st, 3, date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, tm, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, reason, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) == SQLITE_DONE)
        printf("\n  Appointment booked with ID %lld.\n", (long long)sqlite3_last_insert_rowid(db));
    else if (sqlite3_extended_errcode(db) == SQLITE_CONSTRAINT_UNIQUE)
        printf("\n  ! That doctor already has an appointment at this date/time.\n");
    else
        printf("\n  ! Could not book: %s\n", sqlite3_errmsg(db));
    sqlite3_finalize(st);
    pause_screen();
}

static void list_appointments(const char *where) {
    static const int w[] = {5, 11, 6, 18, 18, 18, 10};
    char sql[768];
    snprintf(sql, sizeof sql,
        "SELECT a.appointment_id AS ID, a.appt_date AS Date, a.appt_time AS Time, "
        "p.name AS Patient, d.name AS Doctor, a.reason AS Reason, a.status AS Status "
        "FROM appointments a JOIN patients p USING(patient_id) JOIN doctors d USING(doctor_id) "
        "%s ORDER BY a.appt_date, a.appt_time", where);
    query_table(sql, w);
}

static void update_status(void) {
    int id, ch;
    heading("UPDATE APPOINTMENT STATUS");
    if (!ask_int("Appointment ID", 1, 2000000000, &id)) return;
    if (!row_exists("SELECT 1 FROM appointments WHERE appointment_id=?", id)) {
        printf("\n  ! Appointment not found.\n"); pause_screen(); return;
    }
    printf("  1. Scheduled  2. Completed  3. Cancelled\n");
    if (!ask_int("New status", 1, 3, &ch)) return;
    static const char *names[] = {"", "Scheduled", "Completed", "Cancelled"};
    sqlite3_stmt *st;
    sqlite3_prepare_v2(db, "UPDATE appointments SET status=? WHERE appointment_id=?", -1, &st, NULL);
    sqlite3_bind_text(st, 1, names[ch], -1, SQLITE_STATIC);
    sqlite3_bind_int (st, 2, id);
    if (sqlite3_step(st) == SQLITE_DONE) printf("\n  Status updated to %s.\n", names[ch]);
    else if (sqlite3_extended_errcode(db) == SQLITE_CONSTRAINT_UNIQUE)
        printf("\n  ! Cannot reschedule: the doctor's slot is taken by another appointment.\n");
    else printf("\n  ! Update failed: %s\n", sqlite3_errmsg(db));
    sqlite3_finalize(st);
    pause_screen();
}

static void appointment_menu(void) {
    for (;;) {
        int ch;
        heading("APPOINTMENTS");
        printf("  1. Book appointment\n  2. All appointments\n  3. Today's appointments\n"
               "  4. Update status (complete / cancel)\n  0. Back\n");
        if (!ask_int("Choice", 0, 4, &ch) || ch == 0) return;
        switch (ch) {
            case 1: book_appointment(); break;
            case 2: heading("ALL APPOINTMENTS"); list_appointments(""); pause_screen(); break;
            case 3: heading("TODAY'S APPOINTMENTS");
                    list_appointments("WHERE a.appt_date = date('now','localtime')"); pause_screen(); break;
            case 4: update_status(); break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Medical records                                                     */
/* ------------------------------------------------------------------ */
static void add_record(void) {
    int pid, did = 0;
    char diag[LINE_MAX_IN], rx[LINE_MAX_IN], notes[LINE_MAX_IN];
    heading("ADD MEDICAL RECORD");
    if (!ask_int("Patient ID", 1, 2000000000, &pid)) return;
    if (!row_exists("SELECT 1 FROM patients WHERE patient_id=?", pid)) {
        printf("\n  ! Patient not found.\n"); pause_screen(); return;
    }
    if (!ask_int("Doctor ID (0 = none)", 0, 2000000000, &did)) return;
    if (did && !row_exists("SELECT 1 FROM doctors WHERE doctor_id=?", did)) {
        printf("\n  ! Doctor not found.\n"); pause_screen(); return;
    }
    if (!ask_text("Diagnosis", diag, sizeof diag, 1)) return;
    if (!ask_text("Prescription", rx, sizeof rx, 0)) return;
    if (!ask_text("Notes", notes, sizeof notes, 0)) return;

    sqlite3_stmt *st;
    sqlite3_prepare_v2(db,
        "INSERT INTO medical_records(patient_id,doctor_id,diagnosis,prescription,notes) "
        "VALUES(?,?,?,?,?)", -1, &st, NULL);
    sqlite3_bind_int(st, 1, pid);
    if (did) sqlite3_bind_int(st, 2, did); else sqlite3_bind_null(st, 2);
    sqlite3_bind_text(st, 3, diag, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, rx, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, notes, -1, SQLITE_TRANSIENT);
    printf(sqlite3_step(st) == SQLITE_DONE ? "\n  Record saved.\n" : "\n  ! Could not save record.\n");
    sqlite3_finalize(st);
    pause_screen();
}

static void view_records(void) {
    int pid;
    static const int w[] = {5, 11, 18, 22, 24, 18};
    heading("PATIENT MEDICAL HISTORY");
    if (!ask_int("Patient ID", 1, 2000000000, &pid)) return;
    if (!row_exists("SELECT 1 FROM patients WHERE patient_id=?", pid)) {
        printf("\n  ! Patient not found.\n"); pause_screen(); return;
    }
    sqlite3_stmt *st;
    sqlite3_prepare_v2(db,
        "SELECT r.record_id AS ID, r.visit_date AS Date, COALESCE(d.name,'-') AS Doctor, "
        "r.diagnosis AS Diagnosis, r.prescription AS Prescription, r.notes AS Notes "
        "FROM medical_records r LEFT JOIN doctors d USING(doctor_id) "
        "WHERE r.patient_id=? ORDER BY r.visit_date DESC, r.record_id DESC", -1, &st, NULL);
    sqlite3_bind_int(st, 1, pid);
    print_table(st, w);
    sqlite3_finalize(st);
    pause_screen();
}

static void record_menu(void) {
    for (;;) {
        int ch;
        heading("MEDICAL RECORDS");
        printf("  1. Add record\n  2. View patient history\n  0. Back\n");
        if (!ask_int("Choice", 0, 2, &ch) || ch == 0) return;
        if (ch == 1) add_record(); else view_records();
    }
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */
int main(void) {
    if (sqlite3_open(DB_FILE, &db) != SQLITE_OK) {
        fprintf(stderr, "Cannot open database: %s\n", sqlite3_errmsg(db));
        return 1;
    }
    run_sql("PRAGMA foreign_keys = ON;");
    if (!run_sql_file("schema.sql")) { sqlite3_close(db); return 1; }

    for (;;) {
        int ch;
        heading("HOSPITAL MANAGEMENT SYSTEM");
        printf("  1. Dashboard\n  2. Patients\n  3. Doctors\n  4. Appointments\n"
               "  5. Medical records\n  6. Load demo data\n  0. Exit\n");
        if (!ask_int("Choice", 0, 6, &ch) || ch == 0) break;
        switch (ch) {
            case 1: dashboard(); break;
            case 2: patient_menu(); break;
            case 3: doctor_menu(); break;
            case 4: appointment_menu(); break;
            case 5: record_menu(); break;
            case 6:
                if (scalar_int("SELECT COUNT(*) FROM patients") > 0)
                    printf("\n  Demo data is only loaded into an empty database.\n");
                else if (run_sql_file("sample_data.sql"))
                    printf("\n  Demo data loaded.\n");
                pause_screen();
                break;
        }
    }
    sqlite3_close(db);
    printf("\nGoodbye!\n");
    return 0;
}
