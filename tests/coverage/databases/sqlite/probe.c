/* Run one isolated case through the registered ZX adapter. */
#include "sqlite/database.c"
#include <assert.h>

static ZxRuntime runtime;
static ZxRuntime *r = &runtime;
static ZxValue db;

static ZxValue text(const char *s) {
  return zx_utf8(r, s);
}

static ZxValue native_call(const char *name, ZxValue *args, int n) {
  return zx_call(r, zx_native(r, text(name)), args, n);
}

static ZxValue statement(int op, ZxValue handle, int index, ZxValue data) {
  ZxValue args[] = {zx_number(op), handle, zx_number(index), data};
  return native_call("sqlite.statement", args, 4);
}

/* Open NAME with the request block that <sqlite3.h> fills in ZX memory. */
static int open_name(const char *name, ZxValue *connection) {
  uint32_t size = (uint32_t)strlen(name) + 1;
  uint32_t block = zx_memory_alloc(&r->memory, ZSQL_SLOTS * 8 + 8 + size);
  uint32_t handle = block + ZSQL_SLOTS * 8, path = handle + 8;
  int64_t at[ZSQL_SLOTS] = {path, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, 0,
                            handle};
  unsigned char *memory = r->memory.base;
  memcpy(memory + block, at, sizeof at);
  memset(memory + handle, 0, 8);
  memcpy(memory + path, name, size);
  ZxValue args[] = {zx_number(ZSQL_ENGINE_OPEN), zx_number(block)};
  native_call("sqlite.engine", args, 2);
  memcpy(at, r->memory.base + block, sizeof at);
  *connection = zx_memory_load_value(&r->memory, handle);
  zx_memory_free(&r->memory, block);
  return (int)at[0];
}

static void check_engine(void) {
  ZxValue connection;
  assert(open_name("relative.db", &connection) == SQLITE_CANTOPEN);
  assert(open_name("/missing/folder/test.db", &connection) == SQLITE_CANTOPEN);
  assert(open_name(":memory:", &connection) == SQLITE_OK);
  assert(statement(ZSQL_CLOSE, connection, 0, zx_void()).number == SQLITE_OK);
}

static void check_statement(void) {
  ZxValue none = zx_void(), connection;
  assert(open_name(":memory:", &connection) == SQLITE_OK);
  const char *sql = "SELECT ?1 * 2";
  ZxValue reply =
      statement(ZSQL_PREPARE, connection, 0, zx_byte_string(r, sql, strlen(sql)));
  ZxValue rc = zx_get(r, reply, zx_number(0));
  assert(rc.type == ZX_NUMBER && rc.number == SQLITE_OK);
  ZxValue stmt = zx_get(r, reply, zx_number(1));
  assert(statement(ZSQL_DOUBLE, stmt, 1, zx_number(21.25)).number == SQLITE_OK);
  assert(statement(ZSQL_STEP, stmt, 0, none).number == SQLITE_ROW);
  assert(statement(ZSQL_GET_DOUBLE, stmt, 0, none).number == 42.5);
  assert(statement(ZSQL_STEP, stmt, 0, none).number == SQLITE_DONE);
  assert(statement(ZSQL_FINALIZE, stmt, 0, none).number == SQLITE_OK);
  assert(statement(ZSQL_CLOSE, connection, 0, none).number == SQLITE_OK);
}

static ZxValue method(const char *name) {
  return zx_method(r, db, text(name), NULL, 0);
}

static int sql(const char *name, const char *statement, ZxValue *param, ZxValue *out) {
  ZxValue args[] = {text(statement), zx_array(r, param, param ? 1 : 0)};
  return zx_protected_call(r, zx_get(r, db, text(name)), args,
                           strcmp(name, "exec") == 0 ? 1 : 2, out);
}

static void execute(const char *statement) {
  ZxValue out;
  if (!sql("exec", statement, NULL, &out)) {
    fprintf(stderr, "%s\n", zx_to_utf8(r, out));
    exit(1);
  }
}

static void check(const char *query, const char *key, const char *expected,
                  ZxValue *param) {
  ZxValue rows;
  if (!sql("query", query, param, &rows)) {
    fprintf(stderr, "%s\n", zx_to_utf8(r, rows));
    exit(1);
  }
  if (zx_get(r, rows, text("length")).number < 1) {
    fprintf(stderr, "no result row for %s\n", query);
    exit(1);
  }
  ZxValue row = zx_get(r, rows, zx_number(0));
  char *value = zx_to_utf8(r, zx_get(r, row, text(key)));
  if (strcmp(value, expected)) {
    fprintf(stderr, "expected %s, got %s\n", expected, value);
    exit(1);
  }
  free(value);
}

static int cache_bytes(void) {
  SqliteDatabase *database = ready_database(r, &db, 1, "cache probe");
  int bytes, highwater;
  assert(sqlite3_db_status(database->connection, SQLITE_DBSTATUS_CACHE_USED, &bytes,
                           &highwater, 0) == SQLITE_OK);
  return bytes;
}

int main(int argc, char **argv) {
  assert(argc == 7);
  assert(!strcmp(sqlite3_libversion(), "3.50.4"));
  zx_sqlite_register(r, NULL);
  const char *test = argv[2];
  /* The image of an app that allows native extensions holds this resource. */
  static ZxResource setting = {.mime = "application/vnd.ziran.native-extensions",
                               .bytes = (unsigned char *)"sqlite",
                               .length = 6};
  int extension = !strcmp(test, "extension");
  if (extension) {
    r->program.resources = &setting;
    r->program.resource_count = 1;
    test = "sql";
  }
  ZxValue keys[] = {text("create"), text("nativeExtensions")};
  ZxValue on[] = {zx_boolean(1), zx_boolean(1)};
  ZxValue args[] = {text(argv[1]), text("test.db"),
                    zx_object(r, keys, on, extension ? 2 : 1)};
  if (!strcmp(test, "statement")) {
    check_statement();
  } else if (!strcmp(test, "engine")) {
    check_engine();
  } else if (!strcmp(test, "error")) {
    db = native_call("sqlite.openAt", args, 2);
    char *error = zx_to_utf8(r, method("error"));
    assert(!method("ready").number && *error);
    free(error);
  } else if (!strcmp(test, "open")) {
    db = native_call("sqlite.open", args + 1, 1);
    execute("CREATE TABLE saved(x); INSERT INTO saved VALUES(42)");
    method("close");
    db = native_call("sqlite.open", args + 1, 1);
    check("SELECT x FROM saved", "x", "42", NULL);
  } else {
    db = native_call("sqlite.openAt", args, 3);
    assert(method("ready").number == 1);
    ZxValue result;
    if (!strcmp(test, "sql")) {
      if (*argv[3]) {
        execute(argv[3]);
      }
      if (!strcmp(argv[5], "cache") && !strcmp(argv[6], "decreases")) {
        int before = cache_bytes();
        execute(argv[4]);
        int after = cache_bytes();
        if (after >= before) {
          fprintf(stderr, "page cache did not shrink (%d to %d bytes)\n", before,
                  after);
          return 1;
        }
        check("SELECT length(x) AS n FROM t", "n", "524288", NULL);
      } else {
        check(argv[4], argv[5], argv[6], NULL);
      }
    } else if (!strcmp(test, "autocommit")) {
      assert(method("autocommit").number);
      execute("BEGIN");
      assert(!method("autocommit").number);
      execute("ROLLBACK");
      assert(method("autocommit").number);
    } else if (!strcmp(test, "close") || !strcmp(test, "ready")) {
      method("close");
      assert(!method("ready").number);
      assert(!sql("query", "SELECT 1", NULL, &result));
    } else if (!strcmp(test, "int64")) {
      ZxValue decimal = text("9223372036854775807");
      ZxValue integer = native_call("sqlite.int64", &decimal, 1);
      check("SELECT typeof(?) || '' AS v", "v", "integer", &integer);
      check("SELECT CAST(? AS TEXT) AS v", "v", "9223372036854775807", &integer);
    } else if (!strcmp(test, "query")) {
      ZxValue bound = text("a'b");
      check("SELECT ? AS named", "named", "a'b", &bound);
    } else {
      execute("CREATE TABLE t(x); INSERT INTO t VALUES(3),(4)");
      if (!strcmp(test, "openReadOnly") || !strcmp(test, "openAt")) {
        method("close");
        int snapshot = !strcmp(test, "openReadOnly");
        db = native_call(snapshot ? "sqlite.openReadOnly" : "sqlite.openAt", args, 2);
        assert(sql("exec", "UPDATE t SET x=x", NULL, &result) == !snapshot);
      } else if (!strcmp(test, "run")) {
        ZxValue number = zx_number(7);
        assert(sql("run", "UPDATE t SET x=?", &number, &result));
        assert(result.number == 2);
        check("SELECT sum(x) AS v FROM t", "v", "14", NULL);
      } else {
        assert(!strcmp(test, "exec"));
      }
      check("SELECT count(*) AS n FROM t", "n", "2", NULL);
    }
  }
  if (extension) {
    r->program.resources = NULL;
    r->program.resource_count = 0;
  }
  zx_dispose(r);
  return 0;
}
