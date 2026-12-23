/* Parents made of the methods that the program registered for lists and texts. */
#include <stdio.h>
#include <zx.h>

enum { LISTS = 2, TEXTS = 9 };

static Value method_parent(Value kind) {
  Value it = zxv_object(), methods = zxv_kind_methods(kind);
  for (int i = 0; i < zx_length(methods); i += 3) {
    zxv_define_property(it, zx_get(methods, i),
                        zx_props("value", zx_get(methods, i + 2), "writable", 1));
  }
  return it;
}

static void show(const char *name, Value kind) {
  Value parent = zxv_kind_parent(kind), methods = zxv_kind_methods(kind);
  printf("%s", name);
  /* METHODS has no set order, so go by core number. */
  for (int core = 0; core < 320; core++) {
    for (int i = 0; i < zx_length(methods); i += 3) {
      Value key = zx_get(methods, i);
      if (zx_number(zx_get(methods, i + 1)) == core) {
        printf(" %s %d %d", zxv_utf8(key), core,
               zx_truth(zxv_same(zxv_get(parent, key), zxv_get(parent, key))));
      }
    }
  }
  printf("\n");
}

void look(Value list, Value text) {
  Value kept = zxv_callback(method_parent);
  show("lists", zx(LISTS));
  show("texts", zx(TEXTS));
  if (zxv_same(kept, list)) {
    printf("kept\n");
  }
  printf("%s\n",
         zxv_utf8(zxv_call_this(zxv_get(list, zx("join")), list, zx_list(zx("+")))));
  printf("%s\n",
         zxv_utf8(zxv_call_this(zxv_get(text, zx("slice")), text, zx_list(zx(1)))));
}
