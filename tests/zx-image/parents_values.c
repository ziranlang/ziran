/* Parents that the image names for ordinary values. parents.py adds the table: records
 * (1) have no base, sets (33) are not named, all other kinds extend records. */
#include <stdio.h>
#include <zx.h>

static int made[256];

/* A write would search the parent that is being made. */
static void define(Value parent, const char *key, Value value) {
  zxv_define_property(
      parent, zx(key),
      zx_props("value", value, "writable", zx_bool(1), "configurable", zx_bool(1)));
}

static Value named_parent(Value kind) {
  int number = (int)zx_number(kind);
  made[number]++;
  Value parent = zx_object();
  define(parent, "tag", zx_join("kind ", zx_text(kind)));
  if (number == 1) {
    define(parent, "shared", zx("records"));
  }
  return parent;
}

static void print(Value value) {
  if (zxv_same(value, zx_undefined())) {
    printf(" none");
  } else if (zxv_same(value, zx_null())) {
    printf(" null");
  } else {
    printf(" %s", zxv_utf8(zx_text(value)));
  }
}

static int count(void) {
  int all = 0;
  for (int i = 0; i < 256; i++) {
    all += made[i];
  }
  return all;
}

static void look(const char *name, Value value) {
  int before = count();
  Value missing = zx_get(value, "missing");
  int unmade = count() == before;
  printf("%s:", name);
  print(missing);
  print(zx_get(value, "constructor"));
  print(zx_get(value, "tag"));
  print(zx_get(value, "shared"));
  printf(" %d %d\n", unmade, count() - before);
}

static Value fail(Value object, Value none) {
  (void)none;
  return zx_get(object, "x");
}

static Value work(void) {
  return zx(1);
}

int main(void) {
  look("array", zx_list(1, 2));
  look("another array", zx_list(3));
  look("record", zx_object());
  look("text", zx("text"));
  look("number", zx(5));
  look("boolean", zx_bool(1));
  look("function", zxv_callback(work));
  look("map", zxv_new_map(zx_undefined()));
  look("bytes", zxv_new_bytes(zx(4)));
  look("awaitable", zxv_awaitable_new());
  look("key", zxv_shared_key(zx("name")));
  look("error", zx_get(zxv_protect(zxv_bind(fail, zx_null())), 1));
  look("set", zxv_new_set(zx_undefined()));

  Value list = zx_list(1), records = zxv_kind_parent(zx(1));
  Value lists = zxv_get_prototype(list);
  printf("same %d %d %d\n", zxv_equal(lists, zxv_kind_parent(zx(2))),
         zxv_equal(zxv_get_prototype(lists), records),
         zxv_same(zxv_get_prototype(records), zx_null()));
  printf("unnamed");
  print(zxv_get_prototype(zxv_new_set(zx_undefined())));
  print(zxv_kind_parent(zx(33)));
  printf("\n");
  zx_set(records, "later", "found");
  printf("later");
  print(zx_get(list, "later"));
  print(zx_get(zx(7), "later"));
  print(zx_get(zx("a"), "later"));
  printf("\n");
  zx_set(lists, "later", "nearer");
  printf("nearer");
  print(zx_get(list, "later"));
  print(zx_get(zx_object(), "later"));
  printf("\n");
  Value own = zx_object();
  zx_set(own, "tag", "own");
  zxv_set_prototype(list, own);
  printf("own");
  print(zx_get(list, "tag"));
  print(zx_get(zx_list(2), "tag"));
  printf(" %d\n", (int)zx_length(list));
  zx_set(own, "tag", "changed");
  Value record = zx_object();
  zx_set(record, "tag", "mine");
  printf("write");
  print(zx_get(record, "tag"));
  print(zx_get(zx_object(), "tag"));
  printf("\nholes");
  Value sparse = zx_list(1);
  zx_set(sparse, 3, 4);
  print(zx_get(sparse, 2));
  zx_set(records, "2", "from records");
  print(zx_get(sparse, 2));
  printf("\n");
  if (count() < 0) {
    print(zxv_bind(named_parent, zx(0)));
  }
  return 0;
}
