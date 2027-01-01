/* SQLite: one file, in memory. */
#include "bench.h"
#include <sqlite3.h>

enum { ROWS = 200000, TEXTS = 20000, SIZE = 2000 };

static sqlite3 *db;

static void run(const char *sql) {
  bench_need(sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK, sql,
             sqlite3_errmsg(db));
}

static sqlite3_stmt *prepare(const char *sql) {
  sqlite3_stmt *s = NULL;
  bench_need(sqlite3_prepare_v2(db, sql, -1, &s, NULL) == SQLITE_OK, sql,
             sqlite3_errmsg(db));
  return s;
}

static void step(sqlite3_stmt *s, int expected) {
  bench_need(sqlite3_step(s) == expected, "sqlite3_step", sqlite3_errmsg(db));
}

static void insert(void) {
  run("CREATE TABLE people(id INTEGER PRIMARY KEY, name TEXT, age INTEGER, score "
      "REAL)");
  sqlite3_stmt *s = prepare("INSERT INTO people VALUES(?1, ?2, ?3, ?4)");
  BenchText *names = bench_texts("person %d", ROWS + 1);
  bench_start();
  run("BEGIN");
  for (int i = 1; i <= ROWS; i++) {
    sqlite3_bind_int(s, 1, i);
    sqlite3_bind_text(s, 2, names[i].text, names[i].size, SQLITE_TRANSIENT);
    sqlite3_bind_int64(s, 3, i % 97);
    sqlite3_bind_double(s, 4, i * 0.25);
    step(s, SQLITE_DONE);
    sqlite3_reset(s);
  }
  run("COMMIT");
  bench_add((uint64_t)sqlite3_total_changes(db));
  bench_end("Insert rows", ROWS);
  free(names);
  sqlite3_finalize(s);
}

static void read_row(sqlite3_stmt *s) {
  bench_add((uint64_t)sqlite3_column_int64(s, 0));
  const char *name = (const char *)sqlite3_column_text(s, 1);
  bench_text(name, (size_t)sqlite3_column_bytes(s, 1));
  bench_add((uint64_t)sqlite3_column_int(s, 2));
  bench_real(sqlite3_column_double(s, 3));
}

static void scan(void) {
  sqlite3_stmt *s = prepare("SELECT id, name, age, score FROM people");
  bench_start();
  while (sqlite3_step(s) == SQLITE_ROW) {
    read_row(s);
  }
  bench_end("Read all rows", ROWS);
  sqlite3_finalize(s);
}

static void lookup(void) {
  sqlite3_stmt *s = prepare("SELECT id, name, age, score FROM people WHERE id = ?1");
  bench_start();
  for (int i = 0; i < ROWS; i++) {
    sqlite3_bind_int(s, 1, (int)((int64_t)i * 7919 % ROWS) + 1);
    step(s, SQLITE_ROW);
    read_row(s);
    sqlite3_reset(s);
  }
  bench_end("Find rows by key", ROWS);
  sqlite3_finalize(s);
}

static void update(void) {
  sqlite3_stmt *s = prepare("UPDATE people SET score = ?2 WHERE id = ?1");
  bench_start();
  run("BEGIN");
  for (int i = 1; i <= ROWS; i++) {
    sqlite3_bind_int(s, 1, i);
    sqlite3_bind_double(s, 2, i * 0.5);
    step(s, SQLITE_DONE);
    bench_add((uint64_t)sqlite3_changes(db));
    sqlite3_reset(s);
  }
  run("COMMIT");
  bench_end("Update rows", ROWS);
  sqlite3_finalize(s);
}

static int row(void *data, int count, char **values, char **names) {
  (void)data;
  for (int i = 0; i < count; i++) {
    bench_text(values[i], strlen(values[i]));
    bench_add((unsigned char)names[i][0]);
  }
  return 0;
}

static void callback(void) {
  const char *sql = "SELECT id, name, age FROM people WHERE id <= 100000";
  bench_start();
  bench_need(sqlite3_exec(db, sql, row, NULL, NULL) == SQLITE_OK, sql,
             sqlite3_errmsg(db));
  bench_end("Rows through a callback", 100000);
}

static void blobs(void) {
  run("CREATE TABLE files(id INTEGER PRIMARY KEY, data BLOB)");
  sqlite3_stmt *s = prepare("INSERT INTO files(data) VALUES(?1)");
  static unsigned char data[SIZE];
  for (int i = 0; i < SIZE; i++) {
    data[i] = (unsigned char)(i * 31);
  }
  bench_start();
  run("BEGIN");
  for (int i = 0; i < TEXTS; i++) {
    memcpy(data, &i, sizeof i);
    sqlite3_bind_blob(s, 1, data, SIZE, SQLITE_TRANSIENT);
    step(s, SQLITE_DONE);
    sqlite3_reset(s);
  }
  run("COMMIT");
  sqlite3_finalize(s);
  s = prepare("SELECT data FROM files");
  while (sqlite3_step(s) == SQLITE_ROW) {
    const char *bytes = sqlite3_column_blob(s, 0);
    bench_text(bytes, (size_t)sqlite3_column_bytes(s, 0));
  }
  bench_end("Write and read 2 kB blobs", 2 * TEXTS);
  sqlite3_finalize(s);
}

static void twice(sqlite3_context *c, int count, sqlite3_value **values) {
  (void)count;
  sqlite3_result_int64(c, 2 * sqlite3_value_int64(values[0]));
}

static void function(void) {
  sqlite3_create_function(db, "twice", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC, NULL,
                          twice, NULL, NULL);
  sqlite3_stmt *s = prepare("SELECT sum(twice(age)) FROM people");
  bench_start();
  step(s, SQLITE_ROW);
  bench_add((uint64_t)sqlite3_column_int64(s, 0));
  bench_end("SQL function written in C", ROWS);
  sqlite3_finalize(s);
}

static void statements(void) {
  BenchText *list = bench_texts("SELECT age FROM people -- %d", 20001);
  bench_start();
  for (int i = 1; i <= 20000; i++) {
    sqlite3_stmt *s = prepare(list[i].text);
    step(s, SQLITE_ROW);
    bench_add((uint64_t)sqlite3_column_int(s, 0));
    sqlite3_finalize(s);
  }
  bench_end("Prepare statements", 20000);
  free(list);
}

static void group(void) {
  sqlite3_stmt *s = prepare("SELECT age, count(*), sum(score), max(name) FROM people"
                            " GROUP BY age ORDER BY 3 DESC");
  bench_start();
  while (sqlite3_step(s) == SQLITE_ROW) {
    bench_add((uint64_t)sqlite3_column_int64(s, 1));
    bench_real(sqlite3_column_double(s, 2));
  }
  bench_end("Group and sort in SQL", ROWS);
  sqlite3_finalize(s);
}

int main(void) {
  bench_need(sqlite3_open(":memory:", &db) == SQLITE_OK, "sqlite3_open", "");
  insert();
  scan();
  lookup();
  update();
  callback();
  blobs();
  function();
  statements();
  group();
  sqlite3_close(db);
  return 0;
}
