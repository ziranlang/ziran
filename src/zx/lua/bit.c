#include "library.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>

/* LuaJIT's bit library: operations on signed 32-bit integers. */

static uint32_t bits(const ZxValue *args, size_t n, size_t index, const char *name) {
  double number = lua_check_number(args, n, index, name);
  if (number >= 0 && number < 4294967296.0) {
    return (uint32_t)number;
  }
  double wrapped = fmod(floor(number), 4294967296.0);
  if (wrapped < 0) {
    wrapped += 4294967296.0;
  }
  return (uint32_t)wrapped;
}

static ZxValue result(uint32_t value) {
  return zx_number((double)(int32_t)value);
}

static ZxValue lua_tobit(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return result(bits(args, n, 0, "tobit"));
}

static ZxValue lua_bnot(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return result(~bits(args, n, 0, "bnot"));
}

static ZxValue fold(const ZxValue *args, size_t n, int op, const char *name) {
  uint32_t value = bits(args, n, 0, name);
  for (size_t i = 1; i < n; i++) {
    uint32_t next = bits(args, n, i, name);
    value = op == 0 ? value & next : op == 1 ? value | next : value ^ next;
  }
  return result(value);
}

static ZxValue lua_band(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return fold(args, n, 0, "band");
}

static ZxValue lua_bor(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return fold(args, n, 1, "bor");
}

static ZxValue lua_bxor(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return fold(args, n, 2, "bxor");
}

static ZxValue shift(const ZxValue *args, size_t n, int kind, const char *name) {
  uint32_t value = bits(args, n, 0, name);
  uint32_t amount = bits(args, n, 1, name) & 31;
  switch (kind) {
  case 0:
    return result(value << amount);
  case 1:
    return result(value >> amount);
  case 2:
    return result((uint32_t)((int32_t)value >> amount));
  case 3:
    return result(amount ? (value << amount) | (value >> (32 - amount)) : value);
  default:
    return result(amount ? (value >> amount) | (value << (32 - amount)) : value);
  }
}

static ZxValue lua_lshift(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return shift(args, n, 0, "lshift");
}

static ZxValue lua_rshift(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return shift(args, n, 1, "rshift");
}

static ZxValue lua_arshift(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return shift(args, n, 2, "arshift");
}

static ZxValue lua_rol(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return shift(args, n, 3, "rol");
}

static ZxValue lua_ror(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return shift(args, n, 4, "ror");
}

static ZxValue lua_bswap(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  uint32_t v = bits(args, n, 0, "bswap");
  return result((v >> 24) | ((v >> 8) & 0xff00) | ((v << 8) & 0xff0000) | (v << 24));
}

static ZxValue lua_tohex(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  uint32_t value = bits(args, n, 0, "tohex");
  long long digits = lua_optional_integer(args, n, 1, 8, "tohex");
  int upper = digits < 0;
  if (upper) {
    digits = -digits;
  }
  if (digits > 8) {
    digits = 8;
  }
  char text[16];
  snprintf(text, sizeof text, upper ? "%08X" : "%08x", value);
  return zx_lua_string(r, text + 8 - digits, (size_t)digits);
}

static const LuaFunctionEntry bit_functions[] = {{"arshift", lua_arshift},
                                                 {"band", lua_band},
                                                 {"bnot", lua_bnot},
                                                 {"bor", lua_bor},
                                                 {"bswap", lua_bswap},
                                                 {"bxor", lua_bxor},
                                                 {"lshift", lua_lshift},
                                                 {"rol", lua_rol},
                                                 {"ror", lua_ror},
                                                 {"rshift", lua_rshift},
                                                 {"tobit", lua_tobit},
                                                 {"tohex", lua_tohex},
                                                 {NULL, NULL}};

void lua_open_bit(ZxRuntime *r, ZxValue globals) {
  r->lua_bxor = lua_bxor;
  lua_library(r, globals, "bit", bit_functions);
}
