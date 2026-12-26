#include "../../modules/lua/native.h"
#include <assert.h>
#include <stdio.h>

static void check(ZxRuntime *r, double expected) {
  ZxValue globals = zlua_globals(r);
  assert(zlua_is_table(globals) && !r->frontend && r->describers.type == ZX_VOID);
  ZxValue value = zlua_table_get(globals, zx_utf8(r, "isolated"));
  assert(value.type == ZX_NUMBER && value.number == expected);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long size = ftell(file);
  assert(size > 0 && !fseek(file, 0, SEEK_SET));
  unsigned char *bytes = malloc((size_t)size);
  assert(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
  assert(!fclose(file));
  ZxRuntime host = {0}, guest = {0}, plain = {0};
  zx_load(&host, bytes, (size_t)size);
  zx_load(&guest, bytes, (size_t)size);
  zx_load(&plain, bytes, (size_t)size);
  free(bytes);
  zx_initialize(&host);
  zx_initialize(&guest);
  check(&host, 1);
  check(&guest, 1);
  zlua_table_set(&host, zlua_globals(&host), zx_utf8(&host, "isolated"), zx_number(42));
  check(&host, 42);
  check(&guest, 1);
  zx_dispose(&host);
  check(&guest, 1);
  zx_initialize(&plain);
  check(&plain, 1);
  zx_dispose(&guest);
  check(&plain, 1);
  zx_dispose(&plain);
  puts("PASS host and guest Lua module state isolation");
}
