#include <zx.h>

/* A class made in C: its methods and the kinds of its number fields are in the parent
 * of its objects. */
static Value methods, named;

static double number(Value object, const char *key) {
  return zxv_as_number(zxv_get(object, zxv_string(key)));
}

/* Gets [object, 0 for the sum and 1 for the product]. */
static Value measure(Value binding, Value args) {
  Value self = zxv_get(binding, zxv_number(0));
  double x = number(self, "x"), y = number(self, "y");
  int product = zxv_as_number(zxv_get(binding, zxv_number(1)));
  return zxv_number(product ? x * y : x + y);
}

/* Gets the object itself. */
static Value move(Value self, Value args) {
  zxv_set(self, zxv_string("x"),
          zxv_number(number(self, "x") + zxv_as_number(zxv_get(args, zxv_number(0)))));
  return self;
}

static Value name(Value self, Value args) {
  return zxv_concat(zxv_string("point "),
                    zxv_to_string(zxv_get(self, zxv_string("x"))));
}

/* The method of the class under this one, for the object that is called on. */
static Value longer(Value binding, Value args) {
  Value self = zxv_get(binding, zxv_number(0)), base = zxv_get(binding, zxv_number(1));
  return zxv_concat(zxv_string("named "), zxv_call_receiver(base, self, args));
}

#define share(target, key, function, context)                                          \
  zxv_set(target, zxv_string(key),                                                     \
          zxv_bind_receiver(function, context, zxv_string(key), zxv_undefined()))

static void prepare(void) {
  if (zxv_truth(methods)) {
    return;
  }
  /* 0 is a float, 1 an int, 2 a short, 3 a byte and 4 a boolean. */
  Value kinds =
      zxv_record("x", zxv_number(0), "y", zxv_number(0), "count", zxv_number(1),
                 "little", zxv_number(2), "tiny", zxv_number(3), "on", zxv_number(4));
  methods = zxv_record("[[Numbers]]", kinds);
  share(methods, "sum", measure, zxv_list(zxv_number(0)));
  share(methods, "product", measure, zxv_list(zxv_number(1)));
  share(methods, "move", move, zxv_undefined());
  share(methods, "name", name, zxv_undefined());
  named = zxv_record("[[Numbers]]", kinds);
  zxv_set_prototype(named, methods);
  share(named, "name", longer,
        zxv_list(zxv_property_get(named, zxv_string("name"), zxv_undefined())));
}

Value point(double x, double y) {
  prepare();
  Value self =
      zxv_record("x", zxv_number(0), "y", zxv_number(0), "count", zxv_number(0),
                 "little", zxv_number(0), "tiny", zxv_number(0), "on", zxv_boolean(0));
  zxv_set_prototype(self, methods);
  zxv_set(self, zxv_string("x"), zxv_number(x));
  zxv_set(self, zxv_string("y"), zxv_number(y));
  return self;
}

Value namedPoint(double x, double y) {
  Value self = point(x, y);
  zxv_set_prototype(self, named);
  return self;
}
