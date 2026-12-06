#include "store/store.h"

#include <sqlite3.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "config/config.h"
#include "config/devices.h"

static sqlite3* db;

static const char* SCHEMA =
    "CREATE TABLE IF NOT EXISTS admin_blocks (x1 INTEGER, y1 INTEGER, x2 INTEGER, y2 INTEGER);"
    "CREATE TABLE IF NOT EXISTS fire_points (name TEXT PRIMARY KEY);"
    "CREATE TABLE IF NOT EXISTS runs (id INTEGER PRIMARY KEY AUTOINCREMENT, started_at TEXT, ended_at TEXT,"
    "  end_reason TEXT, phase TEXT);"
    "CREATE TABLE IF NOT EXISTS tests (device_id TEXT, signature TEXT, seen_at TEXT, tested_at TEXT, result TEXT,"
    "  note TEXT, PRIMARY KEY (device_id, signature));"
    "CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY AUTOINCREMENT, at TEXT, msg TEXT, points TEXT,"
    "  guides TEXT);";

static int run(const char* sql) {
    char* err = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) {
        printf("[저장소 오류] %s\n", err ? err : "?");
        sqlite3_free(err);
        return -1;
    }
    return 0;
}

static int runf(const char* sql, const char* types, ...) {
    sqlite3_stmt* st;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) {
        printf("[저장소 오류] %s\n", sqlite3_errmsg(db));
        return -1;
    }
    va_list ap;
    va_start(ap, types);
    for (int i = 0; types[i]; i++) {
        if (types[i] == 'i') {
            sqlite3_bind_int(st, i + 1, va_arg(ap, int));
        } else {
            sqlite3_bind_text(st, i + 1, va_arg(ap, const char*), -1, SQLITE_TRANSIENT);
        }
    }
    va_end(ap);
    int rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE && rc != SQLITE_ROW) {
        printf("[저장소 오류] %s\n", sqlite3_errmsg(db));
        return -1;
    }
    return 0;
}

static void now_text(char* buf, size_t n) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm;
    localtime_r(&ts.tv_sec, &tm);
    size_t len = strftime(buf, n, "%Y-%m-%d %H:%M:%S", &tm);
    snprintf(buf + len, n - len, ".%03d", (int)(ts.tv_nsec / 1000000));
}

static void copy_text(char* dst, size_t n, const unsigned char* src) {
    snprintf(dst, n, "%s", src ? (const char*)src : "");
}

int store_open(const char* path) {
    if (sqlite3_open(path, &db) != SQLITE_OK) {
        printf("[저장소 오류] %s 을 열 수 없음: %s\n", path, sqlite3_errmsg(db));
        return -1;
    }
    sqlite3_busy_timeout(db, 2000);
    sqlite3_exec(db, "ALTER TABLE checks RENAME TO tests", NULL, NULL, NULL);
    if (run(SCHEMA) != 0) {
        return -1;
    }
    sqlite3_exec(db,
                 "DROP TABLE IF EXISTS versions; DROP TABLE IF EXISTS version_files; DROP TABLE IF EXISTS map_rows;"
                 "DROP TABLE IF EXISTS nodes; DROP TABLE IF EXISTS devices; DROP TABLE IF EXISTS leds;"
                 "DROP TABLE IF EXISTS settings;",
                 NULL, NULL, NULL);
    return 0;
}

int store_open_read(const char* path) {
    if (sqlite3_open_v2(path, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        sqlite3_close(db);
        db = NULL;
        return -1;
    }
    sqlite3_busy_timeout(db, 2000);
    return 0;
}

void store_close(void) {
    if (db) {
        sqlite3_close(db);
        db = NULL;
    }
}

void store_save_admin(const Hazards* h) {
    run("BEGIN");
    run("DELETE FROM admin_blocks");
    for (int i = 0; i < h->admin_n; i++) {
        runf("INSERT INTO admin_blocks VALUES (?,?,?,?)", "iiii", h->admin[i].x1, h->admin[i].y1, h->admin[i].x2, h->admin[i].y2);
    }
    run("COMMIT");
}

void store_load_admin(Hazards* h, const Layout* l) {
    sqlite3_stmt* st;
    h->admin_n = 0;
    sqlite3_prepare_v2(db, "SELECT x1, y1, x2, y2 FROM admin_blocks", -1, &st, NULL);
    while (sqlite3_step(st) == SQLITE_ROW && h->admin_n < ADMIN_MAX) {
        Edge e = {sqlite3_column_int(st, 0), sqlite3_column_int(st, 1), sqlite3_column_int(st, 2),
                  sqlite3_column_int(st, 3)};
        if (is_corridor(l, e.x1, e.y1) && is_corridor(l, e.x2, e.y2)) {
            h->admin[h->admin_n++] = e;
        }
    }
    sqlite3_finalize(st);
}

void store_set_fire(const char* point, int on) {
    if (on) {
        runf("INSERT OR IGNORE INTO fire_points VALUES (?)", "s", point);
    } else {
        runf("DELETE FROM fire_points WHERE name = ?", "s", point);
    }
}

int store_get_fire(const char* point) {
    sqlite3_stmt* st;
    int found = 0;
    sqlite3_prepare_v2(db, "SELECT 1 FROM fire_points WHERE name = ?", -1, &st, NULL);
    sqlite3_bind_text(st, 1, point, -1, SQLITE_TRANSIENT);
    found = (sqlite3_step(st) == SQLITE_ROW);
    sqlite3_finalize(st);
    return found;
}

static int test_row(const Config* c, const char* id, char* sig, size_t n) {
    DeviceRef d = device_find(c, id);
    if (d.kind == DEV_NONE) {
        return -1;
    }
    device_signature(c, d, sig, n);
    return runf("INSERT OR IGNORE INTO tests (device_id, signature) VALUES (?,?)", "ss", id, sig);
}

void store_test_seen(const Config* c, const char* id) {
    char sig[128], at[32];
    now_text(at, sizeof at);
    if (test_row(c, id, sig, sizeof sig) == 0) {
        runf("UPDATE tests SET seen_at = ? WHERE device_id = ? AND signature = ?", "sss", at, id, sig);
    }
}

void store_test_result(const Config* c, const char* id, int ok, const char* note) {
    char sig[128], at[32];
    now_text(at, sizeof at);
    if (test_row(c, id, sig, sizeof sig) == 0) {
        runf("UPDATE tests SET tested_at = ?, result = ?, note = ? WHERE device_id = ? AND signature = ?", "sssss", at,
             ok ? "ok" : "fail", note ? note : "", id, sig);
    }
}

int store_test_get(const Config* c, const char* id, TestRecord* rec) {
    char sig[128];
    sqlite3_stmt* st;
    DeviceRef d = device_find(c, id);
    memset(rec, 0, sizeof *rec);
    if (d.kind == DEV_NONE) {
        return 0;
    }
    device_signature(c, d, sig, sizeof sig);
    sqlite3_prepare_v2(db, "SELECT seen_at, tested_at, result, note FROM tests WHERE device_id = ? AND signature = ?", -1,
                       &st, NULL);
    sqlite3_bind_text(st, 1, id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, sig, -1, SQLITE_TRANSIENT);
    int found = (sqlite3_step(st) == SQLITE_ROW);
    if (found) {
        copy_text(rec->seen_at, sizeof rec->seen_at, sqlite3_column_text(st, 0));
        copy_text(rec->tested_at, sizeof rec->tested_at, sqlite3_column_text(st, 1));
        copy_text(rec->result, sizeof rec->result, sqlite3_column_text(st, 2));
        copy_text(rec->note, sizeof rec->note, sqlite3_column_text(st, 3));
    }
    sqlite3_finalize(st);
    return found;
}

void store_test_count(const Config* c, int* total, int* ok, int* bad) {
    *total = device_count(c);
    *ok = *bad = 0;
    for (int n = 0; n < *total; n++) {
        TestRecord rec;
        store_test_get(c, device_at(c, n).id, &rec);
        if (strcmp(rec.result, "ok") == 0) {
            (*ok)++;
        } else if (strcmp(rec.result, "fail") == 0) {
            (*bad)++;
        }
    }
}

int store_run_begin(char* prev_start, size_t n) {
    char at[32];
    now_text(at, sizeof at);
    prev_start[0] = '\0';

    sqlite3_stmt* st;
    sqlite3_prepare_v2(db, "SELECT started_at FROM runs WHERE ended_at IS NULL ORDER BY id DESC LIMIT 1", -1, &st, NULL);
    if (sqlite3_step(st) == SQLITE_ROW) {
        snprintf(prev_start, n, "%.19s", (const char*)sqlite3_column_text(st, 0));
    }
    sqlite3_finalize(st);
    runf("UPDATE runs SET ended_at = ?, end_reason = '비정상 종료 (다음 시작 때 감지)' WHERE ended_at IS NULL", "s", at);

    runf("INSERT INTO runs (started_at, phase) VALUES (?,'BOOT')", "s", at);
    return (int)sqlite3_last_insert_rowid(db);
}

void store_run_phase(int id, const char* phase) {
    if (db && id > 0) {
        runf("UPDATE runs SET phase = ? WHERE id = ?", "si", phase, id);
    }
}

void store_run_end(int id, const char* reason) {
    char at[32];
    now_text(at, sizeof at);
    if (db && id > 0) {
        runf("UPDATE runs SET ended_at = ?, end_reason = ?, phase = 'SHUTDOWN' WHERE id = ?", "ssi", at, reason, id);
    }
}

void store_add_event(const char* msg, const char* points, const char* guides) {
    char at[32];
    now_text(at, sizeof at);
    runf("INSERT INTO events (at, msg, points, guides) VALUES (?,?,?,?)", "ssss", at, msg, points, guides);
}

int store_events(int limit, const char* filter, EventRow row, void* arg) {
    sqlite3_stmt* st;
    char like[128];
    snprintf(like, sizeof like, "%%%s%%", filter ? filter : "");
    sqlite3_prepare_v2(db,
                       "SELECT at, msg, points, guides FROM events"
                       " WHERE msg LIKE ?1 OR points LIKE ?1 OR at LIKE ?1 ORDER BY id DESC LIMIT ?2",
                       -1, &st, NULL);
    sqlite3_bind_text(st, 1, like, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 2, limit);
    int n = 0;
    while (sqlite3_step(st) == SQLITE_ROW) {
        row((const char*)sqlite3_column_text(st, 0), (const char*)sqlite3_column_text(st, 1),
            (const char*)sqlite3_column_text(st, 2), (const char*)sqlite3_column_text(st, 3), arg);
        n++;
    }
    sqlite3_finalize(st);
    return n;
}
