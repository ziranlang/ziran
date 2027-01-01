/* PostgreSQL: a private server on a socket. PQ_TEST names it. */
#include "bench.h"
#include <libpq-fe.h>

enum { ROWS = 200000, QUERIES = 10000, BATCH = 50000, INT4 = 23, TEXT = 25 };

static PGconn *db;

static PGresult *check(PGresult *r, ExecStatusType expected, const char *what) {
  bench_need(PQresultStatus(r) == expected, what, PQerrorMessage(db));
  return r;
}

static void run(const char *sql) {
  PQclear(check(PQexec(db, sql), PGRES_COMMAND_OK, sql));
}

static void copy_in(void) {
  enum { ROOM = 48 };

  char *lines = malloc((ROWS + 1) * ROOM);
  int *sizes = malloc((ROWS + 1) * sizeof *sizes);
  for (int i = 1; i <= ROWS; i++) {
    sizes[i] =
        snprintf(lines + i * ROOM, ROOM, "%d\tperson %d\t%d\t%d.25\n", i, i, i % 97, i);
  }
  bench_start();
  PQclear(check(PQexec(db, "COPY people FROM STDIN"), PGRES_COPY_IN, "COPY"));
  for (int i = 1; i <= ROWS; i++) {
    bench_need(PQputCopyData(db, lines + i * ROOM, sizes[i]) == 1, "PQputCopyData",
               PQerrorMessage(db));
  }
  bench_need(PQputCopyEnd(db, NULL) == 1, "PQputCopyEnd", PQerrorMessage(db));
  PGresult *r = check(PQgetResult(db), PGRES_COMMAND_OK, "COPY");
  bench_text(PQcmdTuples(r), strlen(PQcmdTuples(r)));
  PQclear(r);
  PQclear(PQgetResult(db));
  bench_end("Copy rows to the server", ROWS);
  free(lines);
  free(sizes);
}

static void copy_out(void) {
  char *line = NULL;
  int size;
  bench_start();
  PQclear(check(PQexec(db, "COPY people TO STDOUT"), PGRES_COPY_OUT, "COPY"));
  while ((size = PQgetCopyData(db, &line, 0)) > 0) {
    bench_text(line, (size_t)size);
    PQfreemem(line);
  }
  PQclear(check(PQgetResult(db), PGRES_COMMAND_OK, "COPY"));
  PQclear(PQgetResult(db));
  bench_end("Copy rows from the server", ROWS);
}

static void read_row(const PGresult *r, int row) {
  for (int column = 0; column < 4; column++) {
    if (!PQgetisnull(r, row, column)) {
      bench_text(PQgetvalue(r, row, column), (size_t)PQgetlength(r, row, column));
    }
  }
}

static void scan(void) {
  const char *sql = "SELECT id, name, age, score FROM people ORDER BY id";
  PGresult *r = check(PQexec(db, sql), PGRES_TUPLES_OK, sql);
  bench_start();
  int rows = PQntuples(r);
  for (int i = 0; i < rows; i++) {
    read_row(r, i);
  }
  bench_end("Read a stored result", ROWS);
  PQclear(r);
}

static void fetch(void) {
  const char *sql = "SELECT id, name, age, score FROM people ORDER BY id";
  bench_start();
  PGresult *r = check(PQexec(db, sql), PGRES_TUPLES_OK, sql);
  read_row(r, 0);
  read_row(r, PQntuples(r) - 1);
  PQclear(r);
  bench_end("Fetch a large result", ROWS);
}

static void single(void) {
  bench_start();
  bench_need(PQsendQuery(db, "SELECT id, name, age, score FROM people WHERE id <= 50000"
                             " ORDER BY id") == 1 &&
                 PQsetSingleRowMode(db) == 1,
             "PQsetSingleRowMode", PQerrorMessage(db));
  for (PGresult *r; (r = PQgetResult(db)) != NULL; PQclear(r)) {
    if (PQresultStatus(r) == PGRES_SINGLE_TUPLE) {
      read_row(r, 0);
    }
  }
  bench_end("Read rows one by one", 50000);
}

static void queries(void) {
  PQclear(check(PQprepare(db, "find",
                          "SELECT id, name, age, score FROM people"
                          " WHERE id = $1",
                          1, NULL),
                PGRES_COMMAND_OK, "PQprepare"));
  BenchText *keys = bench_texts("%d", ROWS + 1);
  const char *values[1];
  bench_start();
  for (int i = 0; i < QUERIES; i++) {
    values[0] = keys[i * 7919 % ROWS + 1].text;
    PGresult *r = check(PQexecPrepared(db, "find", 1, values, NULL, NULL, 0),
                        PGRES_TUPLES_OK, "PQexecPrepared");
    read_row(r, 0);
    PQclear(r);
  }
  bench_end("Find rows by key", QUERIES);
  free(keys);
}

static void pipeline(void) {
  PQclear(check(PQprepare(db, "add", "INSERT INTO notes VALUES($1, $2)", 2,
                          (const Oid[]){INT4, TEXT}),
                PGRES_COMMAND_OK, "PQprepare"));
  BenchText *keys = bench_texts("%d", BATCH), *texts = bench_texts("note %d", BATCH);
  const char *values[2];
  bench_start();
  bench_need(PQenterPipelineMode(db) == 1, "PQenterPipelineMode", "");
  for (int i = 0; i < BATCH;) {
    for (int end = i + 500; i < end; i++) {
      values[0] = keys[i].text;
      values[1] = texts[i].text;
      bench_need(PQsendQueryPrepared(db, "add", 2, values, NULL, NULL, 0) == 1,
                 "PQsendQueryPrepared", PQerrorMessage(db));
    }
    bench_need(PQpipelineSync(db) == 1, "PQpipelineSync", PQerrorMessage(db));
    for (int left = 500; left;) {
      PGresult *r = PQgetResult(db);
      if (r) {
        bench_text(PQcmdTuples(check(r, PGRES_COMMAND_OK, "INSERT")), 1);
        PQclear(r);
        left--;
      }
    }
    PGresult *r = PQgetResult(db);
    if (!r) {
      r = PQgetResult(db);
    }
    PQclear(check(r, PGRES_PIPELINE_SYNC, "PQpipelineSync"));
  }
  bench_need(PQexitPipelineMode(db) == 1, "PQexitPipelineMode", PQerrorMessage(db));
  bench_end("Insert rows in a pipeline", BATCH);
  free(keys);
  free(texts);
}

static void escape(void) {
  const char text[] = "It's a text with 'quotes' and \\ signs for a statement";
  char out[2 * sizeof text];
  int error;
  bench_start();
  for (int i = 0; i < ROWS; i++) {
    bench_text(out, PQescapeStringConn(db, out, text, sizeof text - 1, &error));
  }
  bench_end("Escape texts", ROWS);
}

int main(void) {
  db = PQconnectdb(getenv("PQ_TEST"));
  bench_need(PQstatus(db) == CONNECTION_OK, "PQconnectdb", PQerrorMessage(db));
  run("CREATE TEMPORARY TABLE people(id INT PRIMARY KEY, name TEXT, age INT, score"
      " NUMERIC)");
  run("CREATE TEMPORARY TABLE notes(id INT, note TEXT)");
  copy_in();
  scan();
  fetch();
  single();
  copy_out();
  queries();
  pipeline();
  escape();
  PQfinish(db);
  return 0;
}
