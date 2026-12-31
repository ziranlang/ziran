#include "../../modules/lua/native.h"
#include <assert.h>
#include <stdio.h>

static void check(ZxRuntime *r, double expected) {
  ZxValue globals = zlua_globals(r);
  assert(zlua_is_table(globals) && !r->frontend);
  /* Each runtime has its own hook that describes errors of Lua tables. */
  assert(r->describers.type == ZX_ARRAY && r->describers.heap->length == 1);
  ZxValue value = zlua_table_get(globals, zx_utf8(r, "isolated"));
  assert(value.type == ZX_NUMBER && value.number == expected);
}

static void check_native_tables(ZxRuntime *r) {
  assert(zlua_module_name(zx_utf8(r, "lua/base.c"), "base", 4));
  assert(zlua_module_name(zx_utf8(r, "数据/demo/lua/base.c"), "base", 4));
  assert(!zlua_module_name(zx_utf8(r, "otherlua/base.c"), "base", 4));
  assert(!zlua_module_name(zx_utf8(r, "lua/base.cc"), "base", 4));
  assert(!zlua_module_name(zx_utf8(r, "lua/bas.c"), "base", 4));
  assert(!zlua_module_name(zx_utf8(r, "lua/bose.c"), "base", 4));
  ZxValue table = zlua_table(r, 17, 2);
  ZxRoots roots = {r->roots, &table, 1};
  r->roots = &roots;
  zx_collect(r);
  assert(zlua_is_table(table));
  for (size_t i = 1; i <= 3; i++) {
    ZxValue span = table.heap->items[i];
    assert(span.heap->length == (i == 1 ? 17 : 4));
    for (size_t j = 0; j < span.heap->length; j++) {
      assert(span.heap->items[j].type == ZX_VOID);
    }
  }
  zlua_table_set(r, table, zx_number(17), zx_number(9));
  assert(zlua_table_get(table, zx_number(17)).number == 9);
  ZxValue select = zlua_export(r, "base", "select");
  ZxValue args[10] = {zx_utf8(r, "#")};
  ZxRoots arguments = {r->roots, args, 10};
  r->roots = &arguments;
  for (size_t n = 1; n <= 10; n++) {
    ZxValue result = zlua_call(r, 0, select, args, n);
    assert(result.type == ZX_NUMBER && result.number == n - 1);
    assert(zlua_protected_call(r, 0, select, args, n, &result));
    assert(result.type == ZX_NUMBER && result.number == n - 1);
  }
  r->roots = roots.parent;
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
  /* The first native export lookup initializes the module. */
  check(&host, 1);
  check_native_tables(&host);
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
