#include "library.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef double (*Unary)(double);

static ZxValue unary(const ZxValue *args, size_t n, Unary function, const char *name) {
  return zx_number(function(lua_check_number(args, n, 0, name)));
}

#define UNARY(name, function)                                                          \
  static ZxValue lua_##name(ZxRuntime *r, ZxValue self, const ZxValue *args,           \
                            size_t n) {                                                \
    (void)r;                                                                           \
    (void)self;                                                                        \
    return unary(args, n, function, #name);                                            \
  }

UNARY(abs, fabs)
UNARY(acos, acos)
UNARY(asin, asin)
UNARY(atan, atan)
UNARY(ceil, ceil)
UNARY(cos, cos)
UNARY(cosh, cosh)
UNARY(exp, exp)
UNARY(floor, floor)
UNARY(log10, log10)
UNARY(sin, sin)
UNARY(sinh, sinh)
UNARY(sqrt, sqrt)
UNARY(tan, tan)
UNARY(tanh, tanh)

static double degrees(double x) {
  return x * (180.0 / M_PI);
}

static double radians(double x) {
  return x * (M_PI / 180.0);
}

UNARY(deg, degrees)
UNARY(rad, radians)

static ZxValue lua_log(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  double x = lua_check_number(args, n, 0, "log");
  if (lua_is_nil(lua_argument(args, n, 1))) {
    return zx_number(log(x));
  }
  double base = lua_check_number(args, n, 1, "log");
  if (base == 2.0) {
    return zx_number(log2(x));
  }
  if (base == 10.0) {
    return zx_number(log10(x));
  }
  return zx_number(log(x) / log(base));
}

static ZxValue lua_atan2(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return zx_number(atan2(lua_check_number(args, n, 0, "atan2"),
                         lua_check_number(args, n, 1, "atan2")));
}

static ZxValue lua_pow(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return zx_number(
      pow(lua_check_number(args, n, 0, "pow"), lua_check_number(args, n, 1, "pow")));
}

static ZxValue lua_fmod(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return zx_number(
      fmod(lua_check_number(args, n, 0, "fmod"), lua_check_number(args, n, 1, "fmod")));
}

static ZxValue lua_modf(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  double whole;
  double fraction = modf(lua_check_number(args, n, 0, "modf"), &whole);
  ZxValue values[] = {zx_number(whole), zx_number(fraction)};
  return zx_lua_pack(r, values, 2);
}

static ZxValue lua_frexp(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  int exponent;
  double mantissa = frexp(lua_check_number(args, n, 0, "frexp"), &exponent);
  ZxValue values[] = {zx_number(mantissa), zx_number(exponent)};
  return zx_lua_pack(r, values, 2);
}

static ZxValue lua_ldexp(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return zx_number(ldexp(lua_check_number(args, n, 0, "ldexp"),
                         (int)lua_check_integer(args, n, 1, "ldexp")));
}

static ZxValue extreme(const ZxValue *args, size_t n, int maximum, const char *name) {
  double best = lua_check_number(args, n, 0, name);
  for (size_t i = 1; i < n; i++) {
    double value = lua_check_number(args, n, i, name);
    if (maximum ? value > best : value < best) {
      best = value;
    }
  }
  return zx_number(best);
}

static ZxValue lua_max(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return extreme(args, n, 1, "max");
}

static ZxValue lua_min(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return extreme(args, n, 0, "min");
}

/* xoshiro256** seeded through splitmix64. */
static uint64_t random_state[4];
static int random_seeded;

static uint64_t splitmix(uint64_t *x) {
  uint64_t z = (*x += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

static void seed(uint64_t value) {
  for (int i = 0; i < 4; i++) {
    random_state[i] = splitmix(&value);
  }
  random_seeded = 1;
}

static uint64_t rotate(uint64_t x, int k) {
  return (x << k) | (x >> (64 - k));
}

static double random_unit(void) {
  if (!random_seeded) {
    seed(0x5eed);
  }
  uint64_t result = rotate(random_state[1] * 5, 7) * 9;
  uint64_t t = random_state[1] << 17;
  random_state[2] ^= random_state[0];
  random_state[3] ^= random_state[1];
  random_state[1] ^= random_state[2];
  random_state[0] ^= random_state[3];
  random_state[2] ^= t;
  random_state[3] = rotate(random_state[3], 45);
  return (double)(result >> 11) * (1.0 / 9007199254740992.0);
}

static ZxValue lua_random(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  double unit = random_unit();
  if (n == 0) {
    return zx_number(unit);
  }
  long long low = 1, high;
  if (n == 1) {
    high = lua_check_integer(args, n, 0, "random");
  } else {
    low = lua_check_integer(args, n, 0, "random");
    high = lua_check_integer(args, n, 1, "random");
  }
  if (low > high) {
    lua_argument_error(n == 1 ? 0 : 1, "random", "interval is empty");
  }
  return zx_number(floor(unit * (double)(high - low + 1)) + (double)low);
}

static ZxValue lua_randomseed(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)self;
  double value = lua_check_number(args, n, 0, "randomseed");
  uint64_t bits;
  memcpy(&bits, &value, sizeof bits);
  seed(bits);
  return zx_lua_pack(r, NULL, 0);
}

static const LuaFunctionEntry math_functions[] = {{"abs", lua_abs},
                                                  {"acos", lua_acos},
                                                  {"asin", lua_asin},
                                                  {"atan", lua_atan},
                                                  {"atan2", lua_atan2},
                                                  {"ceil", lua_ceil},
                                                  {"cos", lua_cos},
                                                  {"cosh", lua_cosh},
                                                  {"deg", lua_deg},
                                                  {"exp", lua_exp},
                                                  {"floor", lua_floor},
                                                  {"fmod", lua_fmod},
                                                  {"frexp", lua_frexp},
                                                  {"ldexp", lua_ldexp},
                                                  {"log", lua_log},
                                                  {"log10", lua_log10},
                                                  {"max", lua_max},
                                                  {"min", lua_min},
                                                  {"modf", lua_modf},
                                                  {"pow", lua_pow},
                                                  {"rad", lua_rad},
                                                  {"random", lua_random},
                                                  {"randomseed", lua_randomseed},
                                                  {"sin", lua_sin},
                                                  {"sinh", lua_sinh},
                                                  {"sqrt", lua_sqrt},
                                                  {"tan", lua_tan},
                                                  {"tanh", lua_tanh},
                                                  {NULL, NULL}};

void lua_open_math(ZxRuntime *r, ZxValue globals) {
  r->lua_absolute = lua_abs;
  r->lua_floor = lua_floor;
  ZxValue table = lua_library(r, globals, "math", math_functions);
  zx_table_set(r, table, lua_text(r, "pi"), zx_number(M_PI));
  zx_table_set(r, table, lua_text(r, "huge"), zx_number(HUGE_VAL));
}
