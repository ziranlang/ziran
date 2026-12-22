/* Inspect returned root values through the public, language-neutral API. */
#include "zx/runtime.h"
#include "zx/execution_profile.h"
#include "zx/native_abi.h"
#include "zx/sha256.h"
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* AOT code shares the runner's optional profiling pointers. */
_Thread_local ZxHeapProfile *zx_heap_profile;
_Thread_local ZxExecutionProfile *zx_execution_profile;

int main(int argc, char **argv) {
  assert(argc == 4 || argc == 5);
  FILE *file = fopen(argv[1], "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long size = ftell(file);
  assert(size > 0 && !fseek(file, 0, SEEK_SET));
  unsigned char *bytes = malloc((size_t)size);
  assert(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
  assert(!fclose(file));
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, (size_t)size);
  void *native = NULL;
  if (argc == 5) {
    char digest[65];
    zx_sha256_hex(bytes, (size_t)size, digest);
    native = dlopen(argv[4], RTLD_NOW | RTLD_LOCAL);
    if (!native) {
      fprintf(stderr, "%s\n", dlerror());
    }
    assert(native);
    int (*bind)(ZxRuntime *, const char *, const uint32_t *, size_t) =
        dlsym(native, "zx_bind_aot_v2");
    assert(bind && bind(&runtime, digest, zx_native_layout, sizeof zx_native_layout));
    for (uint32_t i = 0; i < runtime.program.function_count; i++) {
      assert(runtime.program.functions[i].native);
    }
  }
  zx_initialize(&runtime);
  ZxModule *root = &runtime.program.modules[runtime.program.root];
  char *name = zx_to_utf8(&runtime, runtime.program.strings[root->id]);
  ZxValue value = zx_export(&runtime, name, "default");
  free(name);
  if (!strcmp(argv[2], "table-score")) {
    ZxValue reader = zx_void();
    for (uint32_t i = 0; i < runtime.program.module_count; i++) {
      char *identity =
          zx_to_utf8(&runtime, runtime.program.strings[runtime.program.modules[i].id]);
      if (strstr(identity, "/lua/lua.c")) {
        reader = zx_export(&runtime, identity, "foreign_get");
      }
      free(identity);
    }
    ZxValue arguments[] = {value, zx_utf8(&runtime, "score")};
    value = zx_call_values(&runtime, reader, arguments, 2);
  }
  if (!strcmp(argv[2], "number") || !strcmp(argv[2], "table-score")) {
    assert(value.type == ZX_NUMBER && value.number == strtod(argv[3], NULL));
  } else {
    assert(value.type == ZX_STRING);
    char *text = zx_to_utf8(&runtime, value);
    assert(!strcmp(text, argv[3]));
    free(text);
  }
  zx_dispose(&runtime);
  if (native) {
    assert(!dlclose(native));
  }
  free(bytes);
  return 0;
}
