#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sqlite3.h>

#include "../../bundle_format.h"
#include "data.h"
#include "../../module.h"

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

static int migrate(DataStore *d) {
  sqlite3_stmt *q;
  int legacy = 0;
  if (sqlite3_exec(
          d->db,
          "CREATE TABLE IF NOT EXISTS app_state("
          "instance TEXT NOT NULL,key TEXT NOT NULL,kind INTEGER NOT NULL,"
          "value INTEGER NOT NULL,text TEXT,PRIMARY KEY(instance,key)) WITHOUT ROWID",
          NULL, NULL, NULL) != SQLITE_OK) {
    return failure(d);
  }
  if (sqlite3_prepare_v2(
          d->db, "SELECT 1 FROM sqlite_master WHERE type='table' AND name='app_values'",
          -1, &q, NULL) != SQLITE_OK) {
    return failure(d);
  }
  if (sqlite3_step(q) == SQLITE_ROW) {
    legacy = 1;
  }
  sqlite3_finalize(q);
  if (!legacy) {
    return 1;
  }
  if (sqlite3_exec(d->db,
                   "INSERT OR REPLACE INTO app_state(instance,key,kind,value,text) "
                   "SELECT instance,key,0,value,NULL FROM app_values",
                   NULL, NULL, NULL) != SQLITE_OK) {
    return failure(d);
  }
  if (sqlite3_exec(d->db, "DROP TABLE app_values", NULL, NULL, NULL) != SQLITE_OK) {
    return failure(d);
  }
  return 1;
}

DataStore *data_open(const char *root, const char *id) {
  if (!root || !*root || !module_id(id)) {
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
    if (mkdir(path, 0700) && errno != EEXIST) {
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
  sqlite3_busy_timeout(d->db, 3000);
  if (!migrate(d)) {
    goto invalid;
  }
  if (sqlite3_prepare_v2(
          d->db, "SELECT kind,value,text FROM app_state WHERE instance=? AND key=?", -1,
          &d->get, NULL) != SQLITE_OK ||
      sqlite3_prepare_v2(d->db,
                         "INSERT OR REPLACE INTO "
                         "app_state(instance,key,kind,value,text) VALUES(?,?,?,?,?)",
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

const DataOps data_posix = {data_open, data_get, data_put, data_close};
