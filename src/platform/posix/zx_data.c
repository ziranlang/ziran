/* Durable scalar storage for the ZX host, using the shared SQLite store. */
#include "../../zx/runtime.h"
#ifndef ZIRAN_NO_SCALAR_DATA
#include "../../data.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include "../windows/host.h"
#endif

typedef struct Database {
  struct Database *next;
  char *name;
  DataStore *store;
} Database;

static DataStore *database(ZxRuntime *r, const char *name) {
  for (Database *d = r->data_host; d; d = d->next) {
    if (!strcmp(d->name, name)) {
      return d->store;
    }
  }
#ifdef _WIN32
  char *windows_base = zx_windows_appdata();
  const char *base = windows_base, *home = NULL;
#else
  const char *base = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
#endif
  if ((!base || !*base) && (!home || !*home)) {
    zx_error("data directory is unavailable");
  }
  size_t n = strlen(base && *base ? base : home) + 32;
  char *root = malloc(n);
  if (!root) {
#ifdef _WIN32
    free(windows_base);
#endif
    zx_error("out of memory");
  }
  snprintf(root, n, base && *base ? "%s/ziran" : "%s/.local/share/ziran",
           base && *base ? base : home);
#ifdef _WIN32
  free(windows_base);
#endif
  Database *d = calloc(1, sizeof *d);
  if (!d) {
    zx_error("out of memory");
  }
  d->store = data_open(root, name);
  free(root);
  if (!d->store) {
    zx_error("cannot open data for %s", name);
  }
  d->name = strdup(name);
  if (!d->name) {
    zx_error("out of memory");
  }
  d->next = r->data_host;
  r->data_host = d;
  return d->store;
}

static DataValue scalar(const char *key, ZxValue v) {
  DataValue result = {.key = key, .kind = v.type == ZX_STRING ? STATE_STR : STATE_INT};
  if (v.type == ZX_NUMBER) {
    if (!isfinite(v.number) || v.number < INT_MIN || v.number > INT_MAX ||
        trunc(v.number) != v.number) {
      zx_error("stored number must be a signed 32-bit integer: %s", key);
    }
    result.value = (int)v.number;
  }
  return result;
}

static ZxValue read_value(ZxRuntime *r, const char *name, const char *key,
                          ZxValue initial) {
  DataValue v = scalar(key, initial);
  char *s = initial.type == ZX_STRING ? zx_to_utf8(r, initial) : NULL;
  v.text = s;
  if (!data_get(database(r, name), "main", key, &v)) {
    zx_error("cannot read data: %s", key);
  }
  ZxValue result =
      v.kind == STATE_STR ? zx_utf8(r, v.text ? v.text : "") : zx_number(v.value);
  free(s);
  return result;
}

static void write_value(ZxRuntime *r, const char *name, const char *key,
                        ZxValue value) {
  DataValue v = scalar(key, value);
  char *s = value.type == ZX_STRING ? zx_to_utf8(r, value) : NULL;
  v.text = s;
  if (!data_put(database(r, name), "main", &v, 1)) {
    zx_error("cannot write data: %s", key);
  }
  free(s);
}

static void close_data(ZxRuntime *r) {
  Database *d = r->data_host;
  while (d) {
    Database *next = d->next;
    data_close(d->store);
    free(d->name);
    free(d);
    d = next;
  }
  r->data_host = NULL;
}

void zx_data_prepare(ZxRuntime *r) {
  r->read_data = read_value;
  r->write_data = write_value;
  r->close_data = close_data;
}
#else
void zx_data_prepare(ZxRuntime *r) {
  (void)r;
}
#endif
