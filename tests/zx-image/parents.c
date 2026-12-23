/* Parents that the image names for its classes. parents.py adds the table, in which
 * class 128 extends records, 129 extends 128, and 130 and 131 extend records. */
#include <stdio.h>
#include <zx.h>

static int made[4];

static void show(const char *name, Value values) {
  printf("%s", name);
  for (int i = 0; i < zx_length(values); i++) {
    Value value = zx_get(values, i);
    if (zxv_same(value, zx_undefined())) {
      printf(" none");
    } else if (zxv_same(value, zx_null())) {
      printf(" null");
    } else {
      printf(" %s", zxv_utf8(zx_text(value)));
    }
  }
  printf("\n");
}

static Value make_base(Value kind) {
  made[0]++;
  Value it = zxv_object();
  zxv_set(it, zx("shared"), zx("base"));
  zxv_set(it, zx("constructor"), zx("Base"));
  return it;
}

static Value make_derived(Value kind) {
  made[1]++;
  Value it = zxv_object();
  zxv_set(it, zx("own"), zx("derived"));
  zxv_set(it, zx("constructor"), zx("Derived"));
  return it;
}

static Value make_late(Value kind) {
  made[2]++;
  if (made[2] == 1) {
    zxv_throw(zx("not yet"));
  }
  Value it = zxv_object();
  zxv_set(it, zx("fine"), zx("now"));
  return it;
}

static Value make_cycle(Value kind) {
  made[3]++;
  zxv_get(zxv_instance(kind, zxv_object()), zx("fine"));
  return zxv_object();
}

static Value read_new(Value kind) {
  return zxv_get(zxv_instance(kind, zxv_object()), zx("fine"));
}

static void attempt(const char *name, int kind) {
  Value outcome = zxv_protect(zxv_bind(read_new, zx(kind)));
  show(name, zx_list(zxv_get(outcome, zx(0)), zxv_to_string(zxv_get(outcome, zx(1)))));
}

int main(void) {
  Value a = zxv_object(), b = zxv_object();
  zxv_set(b, zx("y"), zx(2));
  a = zxv_instance(zx(128), a);
  b = zxv_instance(zx(129), b);
  show("own",
       zx_list(zxv_get(b, zx("y")), zxv_get(b, zx("missing")), made[0], made[1]));
  show("base", zx_list(zxv_get(b, zx("shared")), made[0], made[1]));
  show("derived", zx_list(zxv_get(b, zx("own")), zxv_get(b, zx("constructor")),
                          zxv_get(a, zx("constructor")), made[0], made[1]));
  Value derived = zxv_kind_parent(zx(129)), base = zxv_kind_parent(zx(128));
  show("parents",
       zx_list(zxv_equal(zxv_get_prototype(b), derived),
               zxv_equal(zxv_get_prototype(derived), base), zxv_kind_parent(zx(77))));
  zxv_set(base, zx("late"), zx("seen"));
  show("change", zx_list(zxv_get(a, zx("late")), zxv_get(b, zx("late"))));
  Value other = zxv_object();
  zxv_set(other, zx("shared"), zx("other"));
  zxv_set_prototype(b, other);
  show("one", zx_list(zxv_get(b, zx("shared")),
                      zxv_get(zxv_instance(zx(129), zxv_object()), zx("shared"))));
  zxv_set_prototype(derived, other);
  show("all", zx_list(zxv_get(zxv_instance(zx(129), zxv_object()), zx("shared"))));
  attempt("throws", 130);
  attempt("again", 130);
  attempt("cycle", 131);
  show("counts", zx_list(made[0], made[1], made[2], made[3]));
  /* The image keeps the functions that only its table names. */
  Value kept[] = {make_base, make_derived, make_late, make_cycle};
  if (zxv_equal(a, b)) {
    for (int i = 0; i < 4; i++) {
      show("kept", zx_list(kept[i]));
    }
  }
  return 0;
}
