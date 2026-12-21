/* Compiles the actual host loading helper with a bounded asset-manager double.
 * Closing poisons/unmaps the borrowed buffer before real AOT binding/execution. */
#include "zx/image.h"
#include "zx/runtime.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

typedef struct {
  unsigned char *bytes;
  size_t size;
  int closed;
} AAsset;

typedef struct {
  AAsset asset;
  const char *mode;
} AAssetManager;

enum { AASSET_MODE_BUFFER = 3 };

static AAssetManager manager;
static int bound;
void zx_native_bind(ZxRuntime *);

static AAsset *AAssetManager_open(AAssetManager *m, const char *name, int mode) {
  assert(m == &manager && !strcmp(name, "app.zx") && mode == AASSET_MODE_BUFFER);
  return !strcmp(m->mode, "missing") ? NULL : &m->asset;
}

static off_t AAsset_getLength(AAsset *asset) {
  if (!strcmp(manager.mode, "short")) {
    return 7;
  }
  if (!strcmp(manager.mode, "large")) {
    return 64 * 1024 * 1024 + 1;
  }
  return (off_t)asset->size;
}

static const void *AAsset_getBuffer(AAsset *asset) {
  assert(!asset->closed);
  return !strcmp(manager.mode, "null") ? NULL : asset->bytes;
}

static void AAsset_close(AAsset *asset) {
  assert(!asset->closed);
  assert(munmap(asset->bytes, asset->size) == 0);
  asset->closed = 1;
}

#ifndef ZIRAN_ANDROID_RUNNER
static void bind_checked(ZxRuntime *r) {
  assert(manager.asset.closed);
  for (uint32_t i = 0; i < r->program.function_count; ++i) {
    assert(!r->program.functions[i].body && r->program.functions[i].code);
  }
  zx_native_bind(r);
  ++bound;
}

#define zx_native_bind bind_checked
#endif
#define STARTUP_MARK(phase) ((void)0)
#include "packaged-image-helper.h"
#undef zx_native_bind

int main(int argc, char **argv) {
  assert(argc == 3);
  manager.mode = argv[2];
  for (int repeat = 0; repeat < 3; ++repeat) {
    FILE *in = fopen(argv[1], "rb");
    assert(in && !fseek(in, 0, SEEK_END));
    long size = ftell(in);
    assert(size > 0 && !fseek(in, 0, SEEK_SET));
    manager.asset = (AAsset){.size = (size_t)size};
    manager.asset.bytes = mmap(NULL, (size_t)size, PROT_READ | PROT_WRITE,
                               MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(manager.asset.bytes != MAP_FAILED);
    assert(fread(manager.asset.bytes, 1, (size_t)size, in) == (size_t)size);
    assert(!fclose(in));
    ZxRuntime r = {0};
    if (!strcmp(manager.mode, "layout")) {
      ZxImageLayout layout;
      zx_load_with_layout(&r, manager.asset.bytes, manager.asset.size, &layout);
      printf("%zu\n", layout.resources);
      free(layout.module_offsets);
      free(layout.function_offsets);
      free(layout.resource_payloads);
      zx_dispose(&r);
      AAsset_close(&manager.asset);
      return 0;
    }
    if (!strcmp(manager.mode, "resident-check")) {
      zx_load_resident(&r, manager.asset.bytes, manager.asset.size, NULL);
      int cold = 0;
      for (uint32_t i = 0; i < r.program.function_count; ++i) {
        cold += r.program.functions[i].body != 0;
      }
      assert(cold && !bound);
      zx_dispose(&r);
      AAsset_close(&manager.asset);
      return 0;
    }
    load_packaged_image(&r, &manager);
#ifdef ZIRAN_ANDROID_RUNNER
    assert(!bound && manager.asset.closed);
#else
    assert(bound == repeat + 1 && manager.asset.closed);
#endif
    if (!strcmp(manager.mode, "resource")) {
      assert(r.program.resource_count == 1);
      assert(!strcmp(r.program.resources[0].mime, "application/octet-stream"));
      assert(r.program.resources[0].length == 5);
      assert(!memcmp(r.program.resources[0].bytes, "asset", 5));
    }
    zx_initialize(&r);
    char *module =
        zx_to_utf8(&r, r.program.strings[r.program.modules[r.program.root].id]);
    ZxValue probe = zx_export(&r, module, "probe");
    free(module);
    ZxValue result = zx_call(&r, probe, NULL, 0);
    assert(result.type == ZX_NUMBER && result.number == 43);
    /* Profile-unselected bodies retain ordinary interpreter semantics too. */
    r.program.functions[probe.heap->function].native = zx_interpret;
    result = zx_call(&r, probe, NULL, 0);
    assert(result.type == ZX_NUMBER && result.number == 43);
    zx_dispose(&r);
    zx_dispose(&r);
  }
#ifdef ZIRAN_ANDROID_RUNNER
  puts("PASS packaged runner: unmapped asset, portable execution, repeated disposal");
#else
  puts("PASS packaged image: unmapped asset, real native binding, AOT/interpreter, "
       "repeated disposal");
#endif
  return 0;
}
