/* DuckDB: one database in memory, with one thread. */
#include "bench.h"
#include <duckdb.h>

enum { ROWS = 200000, MANY = 2000000, QUERIES = 5000 };

static duckdb_database base;
static duckdb_connection db;

static void run(const char *sql, duckdb_result *result) {
  duckdb_result none;
  duckdb_state state = duckdb_query(db, sql, result ? result : &none);
  bench_need(state == DuckDBSuccess, sql, duckdb_result_error(result ? result : &none));
  if (!result) {
    duckdb_destroy_result(&none);
  }
}

static void append(void) {
  duckdb_appender appender;
  BenchText *names = bench_texts("person %d", ROWS + 1);
  bench_need(duckdb_appender_create(db, NULL, "people", &appender) == DuckDBSuccess,
             "duckdb_appender_create", "");
  bench_start();
  for (int i = 1; i <= ROWS; i++) {
    duckdb_append_int32(appender, i);
    duckdb_append_varchar_length(appender, names[i].text, (idx_t)names[i].size);
    duckdb_append_int32(appender, i % 97);
    duckdb_append_double(appender, i * 0.25);
    duckdb_appender_end_row(appender);
  }
  bench_need(duckdb_appender_destroy(&appender) == DuckDBSuccess,
             "duckdb_appender_destroy", "");
  bench_end("Append rows", ROWS);
  free(names);
}

static void append_chunks(void) {
  duckdb_appender appender;
  duckdb_logical_type types[] = {duckdb_create_logical_type(DUCKDB_TYPE_BIGINT),
                                 duckdb_create_logical_type(DUCKDB_TYPE_DOUBLE)};
  duckdb_data_chunk chunk = duckdb_create_data_chunk(types, 2);
  idx_t room = duckdb_vector_size();
  duckdb_appender_create(db, NULL, "numbers", &appender);
  bench_start();
  for (int64_t i = 0; i < MANY;) {
    duckdb_data_chunk_reset(chunk);
    int64_t *ids = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunk, 0));
    double *values = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunk, 1));
    idx_t n = 0;
    for (; n < room && i < MANY; n++, i++) {
      ids[n] = i;
      values[n] = (double)i * 0.5;
    }
    duckdb_data_chunk_set_size(chunk, n);
    bench_need(duckdb_append_data_chunk(appender, chunk) == DuckDBSuccess,
               "duckdb_append_data_chunk", "");
  }
  duckdb_appender_destroy(&appender);
  bench_end("Append columns of numbers", MANY);
  duckdb_destroy_data_chunk(&chunk);
  duckdb_destroy_logical_type(&types[0]);
  duckdb_destroy_logical_type(&types[1]);
}

static void read_chunks(void) {
  duckdb_result result;
  bench_start();
  run("SELECT id, value FROM numbers", &result);
  for (duckdb_data_chunk chunk; (chunk = duckdb_fetch_chunk(result)) != NULL;
       duckdb_destroy_data_chunk(&chunk)) {
    idx_t size = duckdb_data_chunk_get_size(chunk);
    int64_t *ids = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunk, 0));
    double *values = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunk, 1));
    for (idx_t i = 0; i < size; i++) {
      bench_add((uint64_t)ids[i]);
      bench_real(values[i]);
    }
  }
  duckdb_destroy_result(&result);
  bench_end("Read columns of numbers", MANY);
}

static void read_texts(void) {
  duckdb_result result;
  bench_start();
  run("SELECT id, name, age, score FROM people", &result);
  for (duckdb_data_chunk chunk; (chunk = duckdb_fetch_chunk(result)) != NULL;
       duckdb_destroy_data_chunk(&chunk)) {
    idx_t size = duckdb_data_chunk_get_size(chunk);
    duckdb_string_t *names =
        duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunk, 1));
    double *scores = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunk, 3));
    for (idx_t i = 0; i < size; i++) {
      bench_text(duckdb_string_t_data(&names[i]), duckdb_string_t_length(names[i]));
      bench_real(scores[i]);
    }
  }
  duckdb_destroy_result(&result);
  bench_end("Read columns of texts", ROWS);
}

static void read_values(void) {
  duckdb_result result;
  run("SELECT id, name, age, score FROM people WHERE id <= 50000", &result);
  bench_start();
  idx_t rows = duckdb_row_count(&result);
  for (idx_t i = 0; i < rows; i++) {
    bench_add((uint64_t)duckdb_value_int64(&result, 0, i));
    char *name = duckdb_value_varchar(&result, 1, i);
    bench_text(name, strlen(name));
    duckdb_free(name);
    bench_add((uint64_t)duckdb_value_int32(&result, 2, i));
    bench_real(duckdb_value_double(&result, 3, i));
  }
  bench_end("Read single values", 50000);
  duckdb_destroy_result(&result);
}

static void find(void) {
  duckdb_prepared_statement s;
  bench_need(duckdb_prepare(db, "SELECT name, score FROM people WHERE id = $1", &s) ==
                 DuckDBSuccess,
             "duckdb_prepare", "");
  bench_start();
  for (int i = 0; i < QUERIES; i++) {
    duckdb_result result;
    duckdb_bind_int32(s, 1, i * 7919 % ROWS + 1);
    bench_need(duckdb_execute_prepared(s, &result) == DuckDBSuccess,
               "duckdb_execute_prepared", duckdb_result_error(&result));
    duckdb_data_chunk chunk = duckdb_fetch_chunk(result);
    double *scores = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunk, 1));
    bench_real(scores[0]);
    duckdb_destroy_data_chunk(&chunk);
    duckdb_destroy_result(&result);
  }
  bench_end("Find rows by key", QUERIES);
  duckdb_destroy_prepare(&s);
}

static void twice(duckdb_function_info info, duckdb_data_chunk input,
                  duckdb_vector output) {
  (void)info;
  idx_t size = duckdb_data_chunk_get_size(input);
  int64_t *from = duckdb_vector_get_data(duckdb_data_chunk_get_vector(input, 0));
  int64_t *to = duckdb_vector_get_data(output);
  for (idx_t i = 0; i < size; i++) {
    to[i] = 2 * from[i];
  }
}

static void function(void) {
  duckdb_scalar_function f = duckdb_create_scalar_function();
  duckdb_logical_type type = duckdb_create_logical_type(DUCKDB_TYPE_BIGINT);
  duckdb_scalar_function_set_name(f, "twice");
  duckdb_scalar_function_add_parameter(f, type);
  duckdb_scalar_function_set_return_type(f, type);
  duckdb_scalar_function_set_function(f, twice);
  bench_need(duckdb_register_scalar_function(db, f) == DuckDBSuccess,
             "duckdb_register_scalar_function", "");
  duckdb_destroy_scalar_function(&f);
  duckdb_destroy_logical_type(&type);
  duckdb_result result;
  bench_start();
  run("SELECT CAST(sum(twice(id)) AS BIGINT) FROM numbers", &result);
  duckdb_data_chunk chunk = duckdb_fetch_chunk(result);
  int64_t *sum = duckdb_vector_get_data(duckdb_data_chunk_get_vector(chunk, 0));
  bench_add((uint64_t)sum[0]);
  duckdb_destroy_data_chunk(&chunk);
  duckdb_destroy_result(&result);
  bench_end("SQL function written in C", MANY);
}

static void group(void) {
  duckdb_result result;
  bench_start();
  run("SELECT age, count(*), sum(score), max(name) FROM people GROUP BY age ORDER BY 1",
      &result);
  bench_add(duckdb_row_count(&result));
  duckdb_destroy_result(&result);
  bench_end("Group and sort in SQL", ROWS);
}

int main(void) {
  bench_need(duckdb_open(NULL, &base) == DuckDBSuccess &&
                 duckdb_connect(base, &db) == DuckDBSuccess,
             "duckdb_open", "");
  run("SET threads = 1", NULL);
  run("CREATE TABLE people(id INTEGER PRIMARY KEY, name VARCHAR, age INTEGER,"
      " score DOUBLE)",
      NULL);
  run("CREATE TABLE numbers(id BIGINT, value DOUBLE)", NULL);
  append();
  append_chunks();
  read_chunks();
  read_texts();
  read_values();
  find();
  function();
  group();
  duckdb_disconnect(&db);
  duckdb_close(&base);
  return 0;
}
