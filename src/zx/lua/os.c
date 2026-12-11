#include "library.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static ZxValue lua_clock(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_number((double)clock() / CLOCKS_PER_SEC);
}

static int field(ZxRuntime *r, ZxValue table, const char *key, int fallback) {
  ZxValue value = zx_table_get(table, lua_text(r, key));
  double number;
  if (lua_is_nil(value)) {
    if (fallback < 0) {
      zx_error("field '%s' missing in date table", key);
    }
    return fallback;
  }
  if (!zx_lua_tonumber(value, &number)) {
    zx_error("field '%s' is not a number", key);
  }
  return (int)number;
}

static ZxValue lua_time(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_argument(args, n, 0);
  if (lua_is_nil(table)) {
    return zx_number((double)time(NULL));
  }
  table = lua_check_table(args, n, 0, "time");
  struct tm when = {0};
  when.tm_sec = field(r, table, "sec", 0);
  when.tm_min = field(r, table, "min", 0);
  when.tm_hour = field(r, table, "hour", 12);
  when.tm_mday = field(r, table, "day", -1);
  when.tm_mon = field(r, table, "month", -1) - 1;
  when.tm_year = field(r, table, "year", -1) - 1900;
  ZxValue dst = zx_table_get(table, lua_text(r, "isdst"));
  when.tm_isdst = lua_is_nil(dst) ? -1 : zx_lua_truth(dst);
  time_t result = mktime(&when);
  if (result == (time_t)-1) {
    return zx_void();
  }
  return zx_number((double)result);
}

static void set_field(ZxRuntime *r, ZxValue table, const char *key, int value) {
  zx_table_set(r, table, lua_text(r, key), zx_number(value));
}

static ZxValue lua_date(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  size_t length;
  char *format = lua_optional_bytes(r, args, n, 0, "%c", &length, "date");
  time_t when = lua_is_nil(lua_argument(args, n, 1))
                    ? time(NULL)
                    : (time_t)lua_check_number(args, n, 1, "date");
  const char *spec = format;
  struct tm parts;
  struct tm *ok;
  if (*spec == '!') {
    ok = gmtime_r(&when, &parts);
    spec++;
  } else {
    ok = localtime_r(&when, &parts);
  }
  if (!ok) {
    free(format);
    return zx_void();
  }
  ZxValue result;
  if (!strcmp(spec, "*t")) {
    result = zx_table(r, 0, 9);
    set_field(r, result, "sec", parts.tm_sec);
    set_field(r, result, "min", parts.tm_min);
    set_field(r, result, "hour", parts.tm_hour);
    set_field(r, result, "day", parts.tm_mday);
    set_field(r, result, "month", parts.tm_mon + 1);
    set_field(r, result, "year", parts.tm_year + 1900);
    set_field(r, result, "wday", parts.tm_wday + 1);
    set_field(r, result, "yday", parts.tm_yday + 1);
    zx_table_set(r, result, lua_text(r, "isdst"), zx_boolean(parts.tm_isdst > 0));
  } else {
    char text[512];
    size_t written = strftime(text, sizeof text, spec, &parts);
    result = zx_lua_string(r, text, written);
  }
  free(format);
  return result;
}

static ZxValue lua_difftime(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return zx_number(lua_check_number(args, n, 0, "difftime") -
                   lua_optional_number(args, n, 1, 0, "difftime"));
}

static ZxValue lua_getenv(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  char *name = lua_check_bytes(r, args, n, 0, NULL, "getenv");
  const char *value = getenv(name);
  free(name);
  return value ? lua_text(r, value) : zx_void();
}

static ZxValue lua_exit(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  ZxValue code = lua_argument(args, n, 0);
  fflush(stdout);
  if (code.type == ZX_BOOLEAN) {
    exit(code.number ? EXIT_SUCCESS : EXIT_FAILURE);
  }
  exit((int)lua_optional_integer(args, n, 0, EXIT_SUCCESS, "exit"));
}

static ZxValue file_result(ZxRuntime *r, int ok, const char *name) {
  if (ok) {
    return zx_boolean(1);
  }
  char message[512];
  snprintf(message, sizeof message, "%s: %s", name, strerror(errno));
  ZxValue values[] = {zx_void(), lua_text(r, message), zx_number(errno)};
  return zx_lua_pack(r, values, 3);
}

static ZxValue lua_remove(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  char *name = lua_check_bytes(r, args, n, 0, NULL, "remove");
  ZxValue result = file_result(r, remove(name) == 0, name);
  free(name);
  return result;
}

static ZxValue lua_rename(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  char *from = lua_check_bytes(r, args, n, 0, NULL, "rename");
  char *to = lua_check_bytes(r, args, n, 1, NULL, "rename");
  ZxValue result = file_result(r, rename(from, to) == 0, from);
  free(from);
  free(to);
  return result;
}

static ZxValue lua_tmpname(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  char name[] = "/tmp/lua_XXXXXX";
  int fd = mkstemp(name);
  if (fd < 0) {
    zx_error("unable to generate a unique filename");
  }
  close(fd);
  return lua_text(r, name);
}

static const LuaFunctionEntry os_functions[] = {
    {"clock", lua_clock},       {"date", lua_date},
    {"difftime", lua_difftime}, {"exit", lua_exit},
    {"getenv", lua_getenv},     {"remove", lua_remove},
    {"rename", lua_rename},     {"time", lua_time},
    {"tmpname", lua_tmpname},   {NULL, NULL}};

void lua_open_os(ZxRuntime *r, ZxValue globals) {
  lua_library(r, globals, "os", os_functions);
}

static const LuaFunctionEntry os_guest_functions[] = {
    {"clock", lua_clock}, {"date", lua_date}, {"difftime", lua_difftime},
    {"time", lua_time},   {NULL, NULL}};

void lua_open_os_guest(ZxRuntime *r, ZxValue globals) {
  lua_library(r, globals, "os", os_guest_functions);
}
