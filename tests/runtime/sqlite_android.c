/* Use the actual provider policy even when testing outside a ZX process. */
#include "../../modules/sqlite/database.c"
#include <assert.h>

static void execute(sqlite3 *db, const char *sql) {
  if (sqlite3_exec(db, sql, NULL, NULL, NULL) != SQLITE_OK) {
    fprintf(stderr, "%s: %s\n", sql, sqlite3_errmsg(db));
    exit(1);
  }
}

static void result(sqlite3 *db, const char *sql, int expected) {
  sqlite3_stmt *stmt = NULL;
  assert(sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK);
  assert(sqlite3_step(stmt) == SQLITE_ROW);
  assert(sqlite3_column_type(stmt, 0) == SQLITE_INTEGER);
  assert(sqlite3_column_int(stmt, 0) == expected);
  assert(sqlite3_step(stmt) == SQLITE_DONE);
  assert(sqlite3_finalize(stmt) == SQLITE_OK);
}

int main(void) {
  sqlite3 *db = NULL;
  assert(sqlite3_libversion_number() == 3054001);
  assert(sqlite3_open(":memory:", &db) == SQLITE_OK);
  execute(db, "PRAGMA temp_store=MEMORY");
  assert(sqlite3_set_authorizer(db, statement_authorize, NULL) == SQLITE_OK);
  assert(sqlite3_exec(db, "ATTACH ':memory:' AS other", NULL, NULL, NULL) ==
         SQLITE_AUTH);
  assert(sqlite3_exec(db, "PRAGMA temp_store=FILE", NULL, NULL, NULL) == SQLITE_AUTH);
  result(db, "SELECT count(*) FROM pragma_function_list WHERE name='load_extension'",
         0);
  assert(sqlite3_exec(db, "SELECT fts3_tokenizer('simple',zeroblob(8))", NULL, NULL,
                      NULL) == SQLITE_ERROR);
  execute(db,
          "CREATE VIRTUAL TABLE a USING fts3(body); INSERT INTO a VALUES('one two');"
          "CREATE VIRTUAL TABLE b USING fts4(body); INSERT INTO b VALUES('one two');"
          "CREATE VIRTUAL TABLE c USING fts5(body); INSERT INTO c VALUES('one two');"
          "CREATE VIRTUAL TABLE boxes USING rtree(id,x0,x1,y0,y1);"
          "INSERT INTO boxes VALUES(1,0,2,0,3),(2,5,7,5,8)");
  result(db, "SELECT count(*) FROM a WHERE a MATCH '(one OR three) AND two'", 1);
  result(db, "SELECT count(*) FROM b WHERE b MATCH 'two'", 1);
  result(db, "SELECT count(*) FROM c WHERE c MATCH 'on*'", 1);
  result(db, "SELECT id FROM boxes WHERE x0<=1 AND x1>=1 AND y0<=2 AND y1>=2", 1);
  result(db, "SELECT sqrt(16)=json_extract('[4]','$[0]')", 1);
  execute(db, "CREATE TABLE t(v TEXT)");
  sqlite3_stmt *stmt = NULL;
  const unsigned short query[] = {'S', 'E', 'L', 'E', 'C', 'T', ' ', 'v',
                                  ' ', 'F', 'R', 'O', 'M', ' ', 't', 0};
  assert(sqlite3_prepare16_v3(db, query, -1, 0, &stmt, NULL) == SQLITE_OK);
  assert(strcmp(sqlite3_column_decltype(stmt, 0), "TEXT") == 0);
  assert(sqlite3_column_decltype16(stmt, 0));
  assert(strcmp(sqlite3_column_origin_name(stmt, 0), "v") == 0);
  assert(sqlite3_finalize(stmt) == SQLITE_OK);
  assert(sqlite3_prepare_v2(db, "EXPLAIN SELECT ?", -1, &stmt, NULL) == SQLITE_OK);
  assert(sqlite3_stmt_isexplain(stmt) == 1);
  assert(sqlite3_bind_int(stmt, 1, 42) == SQLITE_OK);
  char *expanded = sqlite3_expanded_sql(stmt);
  assert(expanded && !strcmp(expanded, "EXPLAIN SELECT 42"));
  sqlite3_free(expanded);
  assert(sqlite3_finalize(stmt) == SQLITE_OK);
  assert(sqlite3_close(db) == SQLITE_OK);
  return 0;
}
