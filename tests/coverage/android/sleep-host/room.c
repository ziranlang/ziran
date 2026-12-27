/* Exercise Room's generated SQL through the registered Ziran SQLite methods. */
#include "zx/runtime.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

void zx_sqlite_register(ZxRuntime *r, void *platform);

static void execute(ZxRuntime *r, ZxValue db, const char *sql) {
  ZxValue source = zx_utf8(r, sql);
  zx_method(r, db, zx_utf8(r, "exec"), &source, 1);
}

int main(int argc, char **argv) {
  assert(argc == 7);
  ZxRuntime runtime = {0};
  ZxRuntime *r = &runtime;
  zx_sqlite_register(r, NULL);
  ZxValue open = zx_native(r, zx_utf8(r, "sqlite.openAt"));
  ZxValue path[] = {zx_utf8(r, argv[1]), zx_utf8(r, "sleep.db")};
  ZxValue db;
  assert(zx_protected_call(r, open, path, 2, &db));
  assert(zx_truth(zx_method(r, db, zx_utf8(r, "ready"), NULL, 0)));
  execute(r, db, "BEGIN IMMEDIATE");
  assert(!zx_truth(zx_method(r, db, zx_utf8(r, "autocommit"), NULL, 0)));
  execute(r, db, argv[2]);
  ZxValue note = zx_utf8(r, argv[3]);
  ZxValue params[] = {note, zx_number(1767200000123.0)};
  ZxValue update[] = {zx_utf8(r, argv[4]), zx_array(r, params, 2)};
  assert(zx_method(r, db, zx_utf8(r, "run"), update, 2).number == 1);
  ZxValue query[] = {zx_utf8(r, argv[5]), zx_array(r, NULL, 0)};
  ZxValue rows = zx_method(r, db, zx_utf8(r, "query"), query, 2);
  ZxValue row = zx_get(r, rows, zx_number(0));
  assert(zx_get(r, row, zx_utf8(r, "start")).number == params[1].number);
  char *saved = zx_to_utf8(r, zx_get(r, row, zx_utf8(r, "note")));
  assert(strcmp(saved, argv[3]) == 0);
  free(saved);
  assert(!strcmp(argv[6], "COMMIT") || !strcmp(argv[6], "ROLLBACK"));
  execute(r, db, argv[6]);
  assert(zx_truth(zx_method(r, db, zx_utf8(r, "autocommit"), NULL, 0)));
  zx_method(r, db, zx_utf8(r, "close"), NULL, 0);
  zx_dispose(r);
  return 0;
}
