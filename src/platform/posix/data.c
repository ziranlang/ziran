#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sqlite3.h>
#ifdef _WIN32
#include "../windows/host.h"
#include <direct.h>
#endif

#include "data.h"

/* A busy disk can hold a commit, and its lock, for many seconds. */
enum { BUSY_TIMEOUT_MS = 30000 };

struct DataStore {
  sqlite3 *db;
  sqlite3_stmt *get, *put;
  char *text;
};

static int failure(DataStore *d) {
  fprintf(stderr, "ziran: database: %s\n", sqlite3_errmsg(d->db));
  return 0;
}

void data_close(DataStore *d) {
  if (!d) {
    return;
  }
  sqlite3_finalize(d->get);
  sqlite3_finalize(d->put);
  sqlite3_close(d->db);
  free(d->text);
  free(d);
}

static int valid_app_id(const char *id) {
  if (!id || !*id) {
    return 0;
  }
  const char *segment = id;
  for (const char *p = id;; p++) {
    unsigned char c = (unsigned char)*p;
    if (!c || c == '/') {
      size_t length = (size_t)(p - segment);
      if (!length || (length == 1 && segment[0] == '.') ||
          (length == 2 && segment[0] == '.' && segment[1] == '.')) {
        return 0;
      }
      if (!c) {
        return 1;
      }
      segment = p + 1;
    } else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) {
      return 0;
    }
  }
}

static int has_row(sqlite3 *db, const char *sql) {
  sqlite3_stmt *query;
  if (sqlite3_prepare_v2(db, sql, -1, &query, NULL) != SQLITE_OK) {
    return -1;
  }
  int result = sqlite3_step(query);
  sqlite3_finalize(query);
  return result == SQLITE_ROW ? 1 : result == SQLITE_DONE ? 0 : -1;
}

/* Another process may hold the write lock for as long as its disk stalls, so an
 * up-to-date store must open without asking for that lock. */
static int migrate(DataStore *d) {
  int current = has_row(d->db, "SELECT 1 FROM sqlite_schema WHERE type='table' AND "
                               "name='app_state' AND NOT EXISTS(SELECT 1 FROM "
                               "sqlite_schema WHERE type='table' AND "
                               "name='app_values')");
  if (current < 0) {
    return failure(d);
  }
  if (current) {
    return 1;
  }
  if (sqlite3_exec(d->db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK) {
    return failure(d);
  }
  if (sqlite3_exec(
          d->db,
          "CREATE TABLE IF NOT EXISTS app_state("
          "instance TEXT NOT NULL,key TEXT NOT NULL,kind INTEGER NOT NULL,"
          "value INTEGER NOT NULL,text TEXT,PRIMARY KEY(instance,key)) WITHOUT ROWID",
          NULL, NULL, NULL) != SQLITE_OK) {
    goto invalid;
  }
  int old = has_row(d->db, "SELECT 1 FROM sqlite_schema WHERE type='table' AND "
                           "name='app_values'");
  if (old < 0) {
    goto invalid;
  }
  if (old) {
    int conflict =
        has_row(d->db, "SELECT 1 FROM app_values AS old JOIN app_state AS current "
                       "USING(instance,key) WHERE current.kind != 0 OR "
                       "current.value IS NOT old.value OR current.text IS NOT NULL "
                       "LIMIT 1");
    if (conflict < 0) {
      goto invalid;
    }
    if (conflict) {
      fputs("ziran: app data migration found conflicting values\n", stderr);
      sqlite3_exec(d->db, "ROLLBACK", NULL, NULL, NULL);
      return 0;
    }
    if (sqlite3_exec(d->db,
                     "INSERT INTO app_state(instance,key,kind,value,text) "
                     "SELECT instance,key,0,value,NULL FROM app_values WHERE 1 "
                     "ON CONFLICT(instance,key) DO NOTHING; DROP TABLE app_values;",
                     NULL, NULL, NULL) != SQLITE_OK) {
      goto invalid;
    }
  }
  if (sqlite3_exec(d->db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK) {
    return 1;
  }
invalid:
  failure(d);
  sqlite3_exec(d->db, "ROLLBACK", NULL, NULL, NULL);
  return 0;
}

DataStore *data_open(const char *root, const char *id) {
  if (!root || !*root || !valid_app_id(id)) {
    return NULL;
  }
  size_t length = strlen(root) + strlen(id) + 11;
  char *path = malloc(length);
  if (!path) {
    return NULL;
  }
  snprintf(path, length, "%s/%s/data.db", root, id);
  for (char *p = path + 1; *p; p++) {
    if (*p != '/') {
      continue;
    }
    *p = 0;
#ifdef _WIN32
    if (p == path + 2 && path[1] == ':') {
      *p = '/';
      continue;
    }
    WCHAR *wide = zx_windows_wide(path);
    int result = wide ? _wmkdir(wide) : -1;
    free(wide);
#else
    int result = mkdir(path, 0700);
#endif
    if (result && errno != EEXIST) {
      fprintf(stderr, "ziran: %s: %s\n", path, strerror(errno));
      free(path);
      return NULL;
    }
    *p = '/';
  }
  DataStore *d = calloc(1, sizeof *d);
  if (!d) {
    free(path);
    return NULL;
  }
  int status =
      sqlite3_open_v2(path, &d->db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
  free(path);
  if (status != SQLITE_OK) {
    goto invalid;
  }
  sqlite3_busy_timeout(d->db, BUSY_TIMEOUT_MS);
#ifndef _WIN32
  /* The store stays open across gestures. Append and sync each commit in the WAL
   * instead of creating and deleting a journal per setting, and let another
   * process read while a commit waits for the disk. Keep full durability when
   * the system stops the process between frames. Changing the mode needs the
   * whole store: while another process holds it, keep the present journal and
   * let a later start change it. */
  status = sqlite3_exec(d->db, "PRAGMA journal_mode=WAL", NULL, NULL, NULL);
  if ((status != SQLITE_OK && status != SQLITE_BUSY) ||
      sqlite3_exec(d->db, "PRAGMA synchronous=FULL", NULL, NULL, NULL) != SQLITE_OK) {
    goto invalid;
  }
#endif
  if (!migrate(d)) {
    data_close(d);
    return NULL;
  }
  if (sqlite3_prepare_v2(
          d->db, "SELECT kind,value,text FROM app_state WHERE instance=? AND key=?", -1,
          &d->get, NULL) != SQLITE_OK ||
      sqlite3_prepare_v2(
          d->db,
          "INSERT INTO app_state(instance,key,kind,value,text) VALUES(?,?,?,?,?) "
          "ON CONFLICT(instance,key) DO UPDATE SET "
          "kind=excluded.kind,value=excluded.value,text=excluded.text "
          "WHERE kind IS NOT excluded.kind OR value IS NOT excluded.value "
          "OR text IS NOT excluded.text",
          -1, &d->put, NULL) != SQLITE_OK) {
    goto invalid;
  }
  return d;
invalid:
  failure(d);
  data_close(d);
  return NULL;
}

int data_get(DataStore *d, const char *instance, const char *key, DataValue *value) {
  sqlite3_stmt *q = d->get;
  sqlite3_reset(q);
  sqlite3_clear_bindings(q);
  if (sqlite3_bind_text(q, 1, instance, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
      sqlite3_bind_text(q, 2, key, -1, SQLITE_TRANSIENT) != SQLITE_OK) {
    return failure(d);
  }
  int result = sqlite3_step(q);
  if (result == SQLITE_DONE) {
    sqlite3_reset(q);
    return 1;
  }
  if (result != SQLITE_ROW) {
    sqlite3_reset(q);
    return failure(d);
  }
  int kind = sqlite3_column_int(q, 0);
  if (kind != value->kind) {
    fprintf(stderr, "ziran: app data %s has the wrong kind\n", key);
    sqlite3_reset(q);
    return 0;
  }
  if (kind == STATE_STR) {
    const unsigned char *text = sqlite3_column_text(q, 2);
    size_t n = text ? strlen((const char *)text) : 0;
    char *text_buffer = realloc(d->text, n + 1);
    if (!text_buffer) {
      sqlite3_reset(q);
      return 0;
    }
    d->text = text_buffer;
    memcpy(d->text, text ? (const char *)text : "", n);
    d->text[n] = 0;
    value->text = d->text;
  } else {
    sqlite3_int64 number = sqlite3_column_int64(q, 1);
    if (sqlite3_column_type(q, 1) != SQLITE_INTEGER || number < INT_MIN ||
        number > INT_MAX) {
      fprintf(stderr, "ziran: database value is not a signed 32-bit integer: %s\n",
              key);
      sqlite3_reset(q);
      return 0;
    }
    value->value = (int)number;
  }
  sqlite3_reset(q);
  return 1;
}

int data_put(DataStore *d, const char *instance, const DataValue *values,
             size_t count) {
  if (sqlite3_exec(d->db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK) {
    return failure(d);
  }
  for (size_t i = 0; i < count; i++) {
    sqlite3_stmt *q = d->put;
    sqlite3_reset(q);
    sqlite3_clear_bindings(q);
    int bad =
        sqlite3_bind_text(q, 1, instance, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
        sqlite3_bind_text(q, 2, values[i].key, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
        sqlite3_bind_int(q, 3, values[i].kind) != SQLITE_OK;
    if (!bad && values[i].kind == STATE_STR) {
      bad = sqlite3_bind_text(q, 5, values[i].text ? values[i].text : "", -1,
                              SQLITE_TRANSIENT) != SQLITE_OK ||
            sqlite3_bind_int(q, 4, 0) != SQLITE_OK;
    } else {
      bad = bad || sqlite3_bind_int(q, 4, values[i].value) != SQLITE_OK;
    }
    if (bad || sqlite3_step(q) != SQLITE_DONE) {
      failure(d);
      sqlite3_reset(q);
      sqlite3_exec(d->db, "ROLLBACK", NULL, NULL, NULL);
      return 0;
    }
    sqlite3_reset(q);
  }
  if (sqlite3_exec(d->db, "COMMIT", NULL, NULL, NULL) != SQLITE_OK) {
    failure(d);
    sqlite3_exec(d->db, "ROLLBACK", NULL, NULL, NULL);
    return 0;
  }
  return 1;
}
