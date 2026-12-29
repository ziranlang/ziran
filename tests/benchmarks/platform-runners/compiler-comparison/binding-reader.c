/* Time only the file reader, alternating complete and indexed builtin scans.
 * Supply an empty temporary apps directory dedicated to this benchmark. */
#include "platform/image.h"
#include "zx/runtime.h"
#include "zx/sha256.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void visit(void *host, const ZxRuntime *r, uint32_t op, uint32_t id) {
  (void)r;
  (void)op;
  (void)id;
  ++*(int *)host;
}

int main(int argc, char **argv) {
  assert(argc == 2 && getenv("ZIRAN_APPS_ROOT"));
  char marker[4096];
  int expected = 0;
  for (int i = -1; i < 62; i++) {
    ZxRuntime r = {0};
    int count = 0;
    ZxImageBindings bindings = {&count, visit};
    int full = i >= 0 && (i + i / 2) % 2 == 0;
    if (full && unlink(marker)) {
      return 1;
    }
    clock_t start = clock();
    zx_load_image_file(&r, argv[1], &bindings);
    double ms = 1000.0 * (clock() - start) / CLOCKS_PER_SEC;
    if (i < 0) {
      char digest[65], key[96], index[65];
      zx_sha256_hex((const char *)r.program.mapped, r.program.mapped_size, digest);
      snprintf(key, sizeof key, "ziran-builtins-1:%s", digest);
      zx_sha256_hex(key, strlen(key), index);
      int n = snprintf(marker, sizeof marker, "%s/verified/%s",
                       getenv("ZIRAN_APPS_ROOT"), index);
      if (n < 0 || (size_t)n >= sizeof marker) {
        return 1;
      }
      expected = count;
      fprintf(stderr, "%s %d visits\n", digest, count);
    } else {
      printf("%d %.3f\n", full, ms);
    }
    if (count != expected || !count || access(marker, F_OK)) {
      return 1;
    }
    zx_dispose(&r);
  }
  return 0;
}
