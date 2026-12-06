#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sqlite3.h>

#include "data.h"
#include "module.h"

struct DataStore { sqlite3 *db; sqlite3_stmt *get, *put; };

static int failure(DataStore *d) {
    fprintf(stderr, "ziran: database: %s\n", sqlite3_errmsg(d->db));
    return 0;
}

void data_close(DataStore *d) {
    if (!d) return;
    sqlite3_finalize(d->get); sqlite3_finalize(d->put);
    sqlite3_close(d->db); free(d);
}

DataStore *data_open(const char *root, const char *id) {
    if (!root || !*root || !module_id(id)) return NULL;
    size_t length = strlen(root) + strlen(id) + 11;
    char *path = malloc(length);
    if (!path) return NULL;
    snprintf(path, length, "%s/%s/data.db", root, id);
    for (char *p = path + 1; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
        if (mkdir(path, 0700) && errno != EEXIST) {
            fprintf(stderr, "ziran: %s: %s\n", path, strerror(errno));
            free(path); return NULL;
        }
        *p = '/';
    }
    DataStore *d = calloc(1, sizeof *d);
    if (!d) { free(path); return NULL; }
    int status = sqlite3_open_v2(path, &d->db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    free(path);
    if (status != SQLITE_OK) goto invalid;
    sqlite3_busy_timeout(d->db, 3000);
    if (sqlite3_exec(d->db,
        "CREATE TABLE IF NOT EXISTS app_values("
        "instance TEXT NOT NULL,key TEXT NOT NULL,value INTEGER NOT NULL,"
        "PRIMARY KEY(instance,key)) WITHOUT ROWID", NULL, NULL, NULL) != SQLITE_OK ||
        sqlite3_prepare_v2(d->db, "SELECT value FROM app_values WHERE instance=? AND key=?", -1, &d->get, NULL) != SQLITE_OK ||
        sqlite3_prepare_v2(d->db, "INSERT OR REPLACE INTO app_values(instance,key,value) VALUES(?,?,?)", -1, &d->put, NULL) != SQLITE_OK) goto invalid;
    return d;
invalid:
    failure(d); data_close(d); return NULL;
}

int data_get(DataStore *d, const char *instance, const char *key, int *value) {
    sqlite3_stmt *q = d->get;
    sqlite3_reset(q); sqlite3_clear_bindings(q);
    if (sqlite3_bind_text(q, 1, instance, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
        sqlite3_bind_text(q, 2, key, -1, SQLITE_TRANSIENT) != SQLITE_OK) return failure(d);
    int result = sqlite3_step(q);
    if (result == SQLITE_DONE) { sqlite3_reset(q); return 1; }
    if (result != SQLITE_ROW) { sqlite3_reset(q); return failure(d); }
    sqlite3_int64 number = sqlite3_column_int64(q, 0);
    if (sqlite3_column_type(q, 0) != SQLITE_INTEGER || number < INT_MIN || number > INT_MAX) {
        fprintf(stderr, "ziran: database value is not a signed 32-bit integer: %s\n", key);
        sqlite3_reset(q); return 0;
    }
    *value = (int)number;
    sqlite3_reset(q); return 1;
}

int data_put(DataStore *d, const char *instance, const DataValue *values, size_t count) {
    if (sqlite3_exec(d->db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK) return failure(d);
    for (size_t i = 0; i < count; i++) {
        sqlite3_stmt *q = d->put;
        sqlite3_reset(q); sqlite3_clear_bindings(q);
        if (sqlite3_bind_text(q, 1, instance, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
            sqlite3_bind_text(q, 2, values[i].key, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
            sqlite3_bind_int(q, 3, values[i].value) != SQLITE_OK || sqlite3_step(q) != SQLITE_DONE) {
            failure(d); sqlite3_reset(q);
            sqlite3_exec(d->db, "ROLLBACK", NULL, NULL, NULL); return 0;
        }
        sqlite3_reset(q);
    }
    if (sqlite3_exec(d->db, "COMMIT", NULL, NULL, NULL) != SQLITE_OK) {
        failure(d); sqlite3_exec(d->db, "ROLLBACK", NULL, NULL, NULL); return 0;
    }
    return 1;
}

const DataOps data_posix = {
    data_open, data_get, data_put, data_close
};
