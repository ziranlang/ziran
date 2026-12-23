/* An image that names only the parent of booleans: no other value has one. Tables are
 * still filled from lists, texts and other tables. */
#include <stdio.h>
#include <zx.h>

static Value truth_parent(Value kind) {
  Value parent = zx_object();
  zx_set(parent, "tag", kind);
  return parent;
}

static int none(Value value) {
  return zxv_same(value, zx_undefined());
}

static Value fail(Value object, Value key) {
  return zx_get(object, "x");
}

int main(void) {
  Value list = zx_list(3, 4, 3), record = zx_props("a", 1);
  printf("boolean %d\n", (int)zx_number(zx_get(zx_bool(0), "tag")));
  printf("none %d %d %d %d %d\n", none(zx_get(list, "constructor")),
         none(zx_get(record, "constructor")), none(zx_get(record, "toString")),
         none(zx_get(zx("a"), "tag")),
         none(zx_get(zxv_new_bytes(zx(2)), "constructor")));
  printf("no parent %d %d\n", zxv_same(zxv_get_prototype(list), zx_null()),
         zxv_same(zxv_get_prototype(record), zx_null()));
  Value set = zxv_new_set(list), pairs = zx_list(zx_list("k", 5));
  Value map = zxv_new_map(pairs);
  printf("filled %d %d %d\n", zx_truth(zx_method(set, "has", 4)),
         zx_truth(zx_method(zxv_new_set(zx("abca")), "has", "c")),
         (int)zx_number(zx_method(map, "get", "k")));
  Value caught = zxv_protect(zxv_bind(fail, zx_null()));
  printf("error %d %d\n", (int)zx_number(zx_get(caught, 0)),
         none(zx_get(zx_get(caught, 1), "constructor")));
  zx_set(record, "b", 2);
  zx_set(list, 5, 6);
  printf("write %d %d %d\n", (int)zx_number(zx_get(record, "b")), (int)zx_length(list),
         none(zx_get(list, 4)));
  if (none(zx(1))) {
    printf("%s\n", zxv_utf8(zx_text(zxv_bind(truth_parent, zx(0)))));
  }
  return 0;
}
