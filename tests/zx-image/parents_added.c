/* Lists, texts, numbers and booleans whose parents have the usual methods and a
 * key of the program. parents_added.ts registers the methods. */
#include <stdio.h>
#include <zx.h>

static Value value_parent(Value kind) {
  Value it = zxv_object(), methods = zxv_kind_methods(kind);
  for (int i = 0; i < zx_length(methods); i += 3) {
    zxv_define_property(it, zx_get(methods, i),
                        zx_props("value", zx_get(methods, i + 2), "writable", 1));
  }
  zxv_define_property(it, zx("tag"),
                      zx_props("value", zx_join("kind ", zx_text(kind)), "writable", 1,
                               "configurable", 1));
  return it;
}

static void tag(const char *name, Value value) {
  printf("%s %s\n", name, zxv_utf8(zx_text(zx_get(value, "tag"))));
}

void look(Value list, Value text) {
  tag("list", list);
  tag("text", text);
  tag("number", zx(5));
  tag("boolean", zx_bool(1));
  Value lists = zxv_kind_parent(zx(2));
  printf("same %d\n", zx_truth(zxv_same(lists, zxv_get_prototype(list))));
  zx_set(lists, "tag", "changed");
  tag("new list", zx_list(1));
  zxv_define_property(list, zx("tag"), zx_props("value", "own", "configurable", 1));
  tag("own", list);
  if (zxv_same(list, text)) {
    zxv_callback(value_parent);
  }
}
