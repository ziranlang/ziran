#include "../../modules/math/sum.h"

static ZxValue math_sum_precise(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t n) {
  (void)fn;
  if (!n) {
    property_error(r, "Math.sumPrecise requires an iterable");
  }
  ZxValue live[] = {iterator_open(r, args[0], 1), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZiranSum sum;
  ziran_sum_init(&sum);
  int minus_zero = 1;
  double exceptional = 0;
  uint64_t count = 0;
  while (iterator_read(r, live[0], &live[1])) {
    if (++count > UINT64_C(9007199254740991)) {
      ZxValue message = zx_utf8(r, "too many numbers for Math.sumPrecise");
      zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &message, 1));
    }
    if (live[1].type != ZX_NUMBER) {
      ZxValue message = zx_utf8(r, "Math.sumPrecise requires numbers");
      close_records(r, zx_void(), live[0], 1,
                    error_new(r, ZX_BUILTIN_TYPE_ERROR, &message, 1));
    }
    double x = live[1].number;
    if (!isfinite(x)) {
      exceptional += x;
      continue;
    }
    minus_zero &= x == 0 && signbit(x);
    ziran_sum_add(&sum, x);
  }
  r->roots = roots.parent;
  return zx_number(exceptional != 0 ? exceptional : ziran_sum_result(&sum, minus_zero));
}

static void math_namespace(ZxRuntime *r, ZxValue object) {
  static const struct {
    const char *name;
    double value;
  } constants[] = {
      {"PI", 3.141592653589793},       {"E", 2.718281828459045},
      {"LN2", 0.6931471805599453},     {"LN10", 2.302585092994046},
      {"LOG2E", 1.4426950408889634},   {"LOG10E", 0.4342944819032518},
      {"SQRT1_2", 0.7071067811865476}, {"SQRT2", 1.4142135623730951},
  };

  int method = PROP_WRITE | PROP_CONFIG;
  for (size_t i = 0; i < sizeof math_statics / sizeof *math_statics; i++) {
    builtin_field(r, object, math_statics[i].name, zx_builtin(r, math_statics[i].id),
                  method);
  }
  for (size_t i = 0; i < sizeof constants / sizeof *constants; i++) {
    builtin_field(r, object, constants[i].name, zx_number(constants[i].value), 0);
  }
  builtin_field(r, object, "sumPrecise",
                zx_native_closure(r, math_sum_precise, NULL, 0), method);
}
