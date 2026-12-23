/* Runs an image in the Wasm engine under Node, which has no window, natives or
   page. globalThis.zxLiveCode chooses how, see src/zx/wasm/live.h. */
#include "zx/image.h"
#include "zx/runtime.h"
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>

void zx_live_bind(ZxRuntime *);

EM_JS(int, beside_the_page, (void),
      { return Object.is(globalThis.zxLiveCode, "live"); });

/* The same bytes in every run, so that all runs can be compared. */
static int random_bytes(void *host, unsigned char *bytes, size_t length) {
  static uint32_t state = 2463534242u;
  (void)host;
  for (size_t i = 0; i < length; i++) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    bytes[i] = (unsigned char)(state >> 24);
  }
  return 1;
}

int main(int argc, char **argv) {
  FILE *file = argc > 1 ? fopen(argv[1], "rb") : NULL;
  if (!file || fseek(file, 0, SEEK_END)) {
    return 2;
  }
  long size = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc((size_t)size + 1);
  if (!bytes || fread(bytes, 1, (size_t)size, file) != (size_t)size) {
    return 2;
  }
  static ZxRuntime r;
  zx_load(&r, bytes, (size_t)size);
  r.random_bytes = random_bytes;
  zx_live_bind(&r);
  zx_start(&r);
#ifndef ZX_NO_ASYNC
  while (zx_async_pending(&r)) {
    zx_async_pump(&r);
    /* Bodies that are made beside the page need the event loop. */
    if (beside_the_page()) {
      emscripten_sleep(0);
    }
  }
#endif
  /* After a suspended call nothing waits for what main returns, and the runtime
     counts as in use. */
  emscripten_force_exit(0);
}
