/* Runs an image in the Wasm engine under Node, which has no window, natives or
   page. globalThis.zxLiveCode chooses how, see src/zx/wasm/live.h. */
#include "live_changes.h"
#include "zx/image.h"
#include "zx/runtime.h"
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>

void zx_live_bind(ZxRuntime *);
void zx_live_release(void);

EM_JS(int, beside_the_page, (void),
      { return Object.is(globalThis.zxLiveCode, "live"); });

/* Which changes to make to the instructions, or 0. */
EM_JS(int, changes, (void), { return globalThis.zxLiveChanges || 0; });

/* The modules made so far, if someone counts them. */
EM_JS(int, modules, (void), {
  const made = globalThis.zxLiveStatistics;
  return made ? made.modules : 0;
});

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
  uint32_t seed = (uint32_t)changes();
  if (seed) {
    change_program(&r, seed);
  }
  if (ZX_EXISTS(ZX_PART_LIVE)) {
    zx_live_bind(&r);
  }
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
  zx_live_release();
  zx_dispose(&r);
#ifndef ZX_NO_ASYNC
  /* What was still planned must not touch the closed program. */
  int before = modules();
  if (beside_the_page()) {
    emscripten_sleep(20);
  }
  if (modules() != before) {
    fputs("translated a closed program\n", stderr);
    emscripten_force_exit(3);
  }
#endif
  /* After a suspended call nothing waits for what main returns, and the runtime
     counts as in use. */
  emscripten_force_exit(0);
}
