#include "zx/runtime.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ziran_lua_compiler_register(ZxRuntime *, void *);

static ZxValue compile(ZxRuntime *r, const char *source, const char *name) {
  ZxValue args[] = {zx_byte_string(r, source, strlen(source)), zx_utf8(r, name)};
  return zx_call(r, zx_native(r, zx_utf8(r, "lua.compile")), args, 2);
}

int main(int argc, char **argv) {
  assert(argc == 1 || argc == 2);
  ZxRuntime r = {0};
  ziran_lua_compiler_register(&r, NULL);
  for (unsigned attempt = 0; attempt < 3; attempt++) {
    ZxValue pair =
        compile(&r, "local x = 41; return function() return x + 1 end", "=probe");
    assert(pair.type == ZX_ARRAY && pair.heap->length == 2);
    assert(pair.heap->items[1].type == ZX_VOID);
    ZxValue bytes = pair.heap->items[0];
    assert(bytes.type == ZX_STRING && bytes.heap->length > 12);
    const char *data = zx_byte_view(&r, bytes);
    assert(!memcmp(data, "ZX01", 4));
    if (argc == 2 && !attempt) {
      FILE *output = fopen(argv[1], "wb");
      assert(output);
      assert(fwrite(data, 1, bytes.heap->length, output) == bytes.heap->length);
      assert(!fclose(output));
    }
    ZxRuntime image = {0};
    zx_load(&image, (const unsigned char *)data, bytes.heap->length);
    assert(image.program.module_count == 2 && image.program.entry == 0);
    char *id = zx_to_utf8(&image, image.program.strings[image.program.modules[0].id]);
    assert(!strcmp(id, "@external/ziran/lua/lua"));
    free(id);
    zx_initialize(&image);
    ZxValue entry =
        image.program.modules[image.program.root].globals[image.program.entry];
    assert(entry.type == ZX_FUNCTION && entry.heap->length == 1);
    zx_dispose(&image);
    assert(r.program.function_count == 0 && r.program.module_count == 0 &&
           r.program.string_count == 0);
  }
  ZxValue pair = compile(&r, "x = ", "=syntax");
  assert(pair.type == ZX_ARRAY && pair.heap->items[0].type == ZX_VOID);
  char *message = zx_to_utf8(&r, pair.heap->items[1]);
  assert(strstr(message, "syntax:1:") && strstr(message, "<eof>"));
  free(message);
  zx_dispose(&r);
  puts("PASS: optional Lua compiler returns verified images, preserves its caller and "
       "reports syntax errors");
}
