/* Exercise the compiler-side reader and writer without running initializers. */
#include "zx/wasm/typed_module.h"
#include "zx/image.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  assert(argc == 3 || argc == 5);
  FILE *in = fopen(argv[1], "rb");
  assert(in && !fseek(in, 0, SEEK_END));
  long length = ftell(in);
  assert(length > 0 && !fseek(in, 0, SEEK_SET));
  unsigned char *data = malloc((size_t)length);
  assert(data && fread(data, 1, length, in) == (size_t)length && !fclose(in));
  ZxRuntime r = {0};
  char message[256];
  assert(zx_protected_load(&r, data, length, message, sizeof message));
  uint32_t id = UINT32_MAX;
  for (uint32_t i = 0; i < r.program.function_count; i++) {
    const ZxFunction *f = r.program.functions + i;
    char *name = zx_to_utf8(&r, r.program.strings[f->name]);
    if (!strcmp(name, argv[2])) {
      assert(id == UINT32_MAX);
      id = i;
    }
    free(name);
  }
  assert(id != UINT32_MAX);
  size_t size;
  unsigned char *bytes = zx_wasm_typed_module(&r, id, &size);
  if (argc == 5) {
    ZxWasmTypedCache cache = {.limit = 4 << 20};
    unsigned char *previous = NULL;
    FILE *file = fopen(argv[3], "rb");
    if (file) {
      previous = malloc(cache.limit);
      assert(previous);
      cache.previous = previous;
      cache.previous_size = fread(previous, 1, cache.limit, file);
      assert(feof(file) && !fclose(file));
    }
    size_t linked_size;
    unsigned char *linked = zx_wasm_typed_incremental(&r, &id, 1, &linked_size, &cache);
    assert(bytes && linked && linked_size == size && !memcmp(bytes, linked, size));
    fprintf(stderr, "reused %u bodies\n", cache.reused);
    assert(cache.reused == strtoul(argv[4], NULL, 10));
    assert(cache.next && cache.next_size);
    file = fopen(argv[3], "wb");
    assert(file && fwrite(cache.next, 1, cache.next_size, file) == cache.next_size &&
           !fclose(file));
    free(cache.next);
    free(linked);
    free(previous);
  }
  if (bytes) {
    assert(size && fwrite(bytes, 1, size, stdout) == size);
  } else {
    assert(!size);
  }
  int status = bytes ? 0 : 2;
  free(bytes);
  zx_dispose(&r);
  free(data);
  return status;
}
