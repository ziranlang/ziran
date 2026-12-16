/* Native provider consumer: no parser internals and no display operations. */
#include "zx/runtime.h"
#include <stdio.h>
#include <stdlib.h>

void zx_gnumeric_register(ZxRuntime *, void *);

int main(int argc, char **argv) {
  if (argc != 2 && argc != 3) {
    return 2;
  }
  ZxRuntime runtime = {0};
  zx_gnumeric_register(&runtime, NULL);
  ZxValue input = zx_utf8(&runtime, argv[1]);
  ZxValue open = zx_native(&runtime, zx_utf8(&runtime, "gnumeric.open"));
  ZxValue book = zx_call(&runtime, open, &input, 1);
  if (book.type != ZX_USERDATA) {
    return 3;
  }
  if (argc == 3) {
    ZxValue arguments[] = {zx_utf8(&runtime, argv[2])};
    ZxValue save = zx_get(&runtime, book, zx_utf8(&runtime, "save"));
    if (!zx_truth(zx_call(&runtime, save, arguments, 1))) {
      return 4;
    }
  } else {
    ZxValue method = zx_get(&runtime, book, zx_utf8(&runtime, "csvText"));
    ZxValue value = zx_call(&runtime, method, NULL, 0);
    char *text = zx_to_utf8(&runtime, value);
    fputs(text, stdout);
    free(text);
  }
  zx_dispose(&runtime);
  return 0;
}
