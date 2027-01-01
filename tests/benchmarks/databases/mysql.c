/* MySQL and MariaDB: a private server on a socket, which MYSQL_TEST names. */
#include "bench.h"
#include <mysql.h>

enum { ROWS = 200000, QUERIES = 10000 };

static MYSQL *db;

static void run(const char *sql, size_t size) {
  bench_need(!mysql_real_query(db, sql, size), "mysql_real_query", mysql_error(db));
}

static void insert(void) {
  enum { BATCHES = ROWS / 1000, ROOM = 48 * 1024 };

  char *sql = malloc(BATCHES * ROOM);
  size_t sizes[BATCHES];
  for (int batch = 0, i = 1; batch < BATCHES; batch++) {
    char *to = sql + batch * ROOM;
    size_t size = (size_t)snprintf(to, ROOM, "INSERT INTO people VALUES");
    for (int end = i + 1000; i < end; i++) {
      size += (size_t)snprintf(to + size, ROOM - size, "(%d,'person %d',%d,%d.25),", i,
                               i, i % 97, i);
    }
    sizes[batch] = size - 1;
  }
  bench_start();
  for (int batch = 0; batch < BATCHES; batch++) {
    run(sql + batch * ROOM, sizes[batch]);
    bench_add((uint64_t)mysql_affected_rows(db));
  }
  bench_end("Insert rows as text", ROWS);
  free(sql);
}

static void read_row(MYSQL_RES *result, MYSQL_ROW row) {
  unsigned long *sizes = mysql_fetch_lengths(result);
  for (int i = 0; i < 4; i++) {
    if (row[i]) {
      bench_text(row[i], sizes[i]);
    }
  }
}

static const char all[] = "SELECT id, name, age, score FROM people ORDER BY id";

static void fetch(void) {
  MYSQL_ROW row;
  bench_start();
  run(all, sizeof all - 1);
  MYSQL_RES *result = mysql_store_result(db);
  bench_need(result != NULL, "mysql_store_result", mysql_error(db));
  while ((row = mysql_fetch_row(result)) != NULL) {
    read_row(result, row);
  }
  mysql_free_result(result);
  bench_end("Fetch a large result", ROWS);
}

static void stream(void) {
  MYSQL_ROW row;
  bench_start();
  run(all, sizeof all - 1);
  MYSQL_RES *result = mysql_use_result(db);
  bench_need(result != NULL, "mysql_use_result", mysql_error(db));
  while ((row = mysql_fetch_row(result)) != NULL) {
    read_row(result, row);
  }
  mysql_free_result(result);
  bench_end("Read rows one by one", ROWS);
}

static MYSQL_STMT *prepare(const char *sql) {
  MYSQL_STMT *s = mysql_stmt_init(db);
  bench_need(s && !mysql_stmt_prepare(s, sql, (unsigned long)strlen(sql)), sql,
             mysql_error(db));
  return s;
}

typedef struct Person {
  int id, age;
  double score;
  char name[32];
  unsigned long size;
} Person;

static void describe(MYSQL_BIND bind[4], Person *p) {
  memset(bind, 0, 4 * sizeof *bind);
  bind[0].buffer_type = bind[2].buffer_type = MYSQL_TYPE_LONG;
  bind[0].buffer = &p->id;
  bind[1].buffer_type = MYSQL_TYPE_STRING;
  bind[1].buffer = p->name;
  bind[1].buffer_length = sizeof p->name;
  bind[1].length = &p->size;
  bind[2].buffer = &p->age;
  bind[3].buffer_type = MYSQL_TYPE_DOUBLE;
  bind[3].buffer = &p->score;
}

static void read_person(const Person *p) {
  bench_add((uint64_t)p->id);
  bench_text(p->name, p->size);
  bench_add((uint64_t)p->age);
  bench_real(p->score);
}

static void rows(void) {
  Person p;
  MYSQL_BIND bind[4];
  MYSQL_STMT *s = prepare(all);
  describe(bind, &p);
  bench_start();
  bench_need(!mysql_stmt_bind_result(s, bind) && !mysql_stmt_execute(s) &&
                 !mysql_stmt_store_result(s),
             "mysql_stmt_execute", mysql_stmt_error(s));
  while (!mysql_stmt_fetch(s)) {
    read_person(&p);
  }
  bench_end("Fetch a prepared result", ROWS);
  mysql_stmt_close(s);
}

static void find(void) {
  Person p;
  int key;
  MYSQL_BIND bind[4], in;
  MYSQL_STMT *s = prepare("SELECT id, name, age, score FROM people WHERE id = ?");
  describe(bind, &p);
  memset(&in, 0, sizeof in);
  in.buffer_type = MYSQL_TYPE_LONG;
  in.buffer = &key;
  mysql_stmt_bind_param(s, &in);
  mysql_stmt_bind_result(s, bind);
  bench_start();
  for (int i = 0; i < QUERIES; i++) {
    key = i * 7919 % ROWS + 1;
    bench_need(!mysql_stmt_execute(s) && !mysql_stmt_fetch(s), "mysql_stmt_fetch",
               mysql_stmt_error(s));
    read_person(&p);
    mysql_stmt_free_result(s);
  }
  bench_end("Find rows by key", QUERIES);
  mysql_stmt_close(s);
}

static void prepared(void) {
  Person p;
  MYSQL_BIND bind[4];
  MYSQL_STMT *s = prepare("INSERT INTO copies VALUES(?, ?, ?, ?)");
  describe(bind, &p);
  mysql_stmt_bind_param(s, bind);
  BenchText *names = bench_texts("person %d", QUERIES + 1);
  bench_start();
  run("BEGIN", 5);
  for (int i = 1; i <= QUERIES; i++) {
    p.id = i;
    p.age = i % 97;
    p.score = i * 0.25;
    memcpy(p.name, names[i].text, sizeof p.name);
    p.size = (unsigned long)names[i].size;
    bench_need(!mysql_stmt_execute(s), "mysql_stmt_execute", mysql_stmt_error(s));
    bench_add((uint64_t)mysql_stmt_affected_rows(s));
  }
  run("COMMIT", 6);
  bench_end("Insert prepared rows", QUERIES);
  free(names);
  mysql_stmt_close(s);
}

static void escape(void) {
  const char text[] = "It's a text with 'quotes' and \\ signs for a statement";
  char out[2 * sizeof text];
  bench_start();
  for (int i = 0; i < ROWS; i++) {
    bench_text(out, mysql_real_escape_string(db, out, text, sizeof text - 1));
  }
  bench_end("Escape texts", ROWS);
}

int main(void) {
  db = mysql_init(NULL);
  bench_need(mysql_real_connect(db, NULL, "root", NULL, "test", 0, getenv("MYSQL_TEST"),
                                0) != NULL,
             "mysql_real_connect", mysql_error(db));
  const char people[] = "CREATE TEMPORARY TABLE people(id INT PRIMARY KEY, name"
                        " VARCHAR(40), age INT, score DECIMAL(12,2)) ENGINE=InnoDB";
  const char copies[] = "CREATE TEMPORARY TABLE copies(id INT PRIMARY KEY, name"
                        " VARCHAR(40), age INT, score DOUBLE) ENGINE=InnoDB";
  run(people, sizeof people - 1);
  run(copies, sizeof copies - 1);
  insert();
  fetch();
  stream();
  rows();
  find();
  prepared();
  escape();
  mysql_close(db);
  return 0;
}
