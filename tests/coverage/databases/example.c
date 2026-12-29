/* Run from the SDK root with ./ziran run tests/coverage/databases/example.c */
#include <duckdb.h>
#include <libpq-fe.h>
#include <mysql.h>
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>

/* Round-trip binary data, including a zero byte, without a network connection. */
int main(void) {
  const unsigned char input[] = {0, 39, 92, 255};
  char hex[2 * sizeof input + 3] = "\\x";
  if (mysql_hex_string(hex + 2, (const char *)input, sizeof input) !=
      2 * sizeof input) {
    return 1;
  }
  size_t size = 0;
  unsigned char *bytes = PQunescapeBytea((const unsigned char *)hex, &size);
  sqlite3 *db = NULL;
  sqlite3_stmt *query = NULL;
  duckdb_value value = NULL;
  int result = 1;
  if (bytes && size == sizeof input && sqlite3_open(":memory:", &db) == SQLITE_OK &&
      sqlite3_prepare_v2(db, "SELECT ?1", -1, &query, NULL) == SQLITE_OK &&
      sqlite3_bind_blob(query, 1, bytes, (int)size, SQLITE_TRANSIENT) == SQLITE_OK &&
      sqlite3_step(query) == SQLITE_ROW &&
      sqlite3_column_type(query, 0) == SQLITE_BLOB) {
    const void *blob = sqlite3_column_blob(query, 0);
    if (blob && sqlite3_column_bytes(query, 0) == (int)size) {
      value = duckdb_create_blob(blob, size);
    }
  }
  PQfreemem(bytes);
  sqlite3_finalize(query);
  sqlite3_close(db);
  if (value) {
    duckdb_blob copy = duckdb_get_blob(value);
    duckdb_destroy_value(&value);
    if (copy.data && copy.size == sizeof input &&
        !memcmp(copy.data, input, sizeof input)) {
      printf("Binary round trip passed for %s\n", hex);
      result = 0;
    }
    duckdb_free(copy.data);
  }
  return result;
}
