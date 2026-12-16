/* The control binder verifies the exact image digest and local ABI before we
 * install any benchmark entry. Keep non-candidate functions in the C group. */
#define zx_bind_aot_v2 zx_bind_control
#include "bindings.c"
#undef zx_bind_aot_v2
#include "zx/numeric_views.h"
#include <stdio.h>
#include <stdlib.h>

typedef double Scalar(double, double);
typedef double Caller(Scalar *, double, double);
typedef double Scan(const unsigned char *, size_t, double, unsigned char *);

typedef struct {
  uint32_t op, dst, a, b, c;
} Step;

typedef struct {
  uint32_t id, kind, module, slot;
  ZxNative wrapper;
  void *entry;
  const Step *steps;
  size_t count;
  void *handle;
  size_t calls;
} Kernel;

#ifdef PROBE_JIT
extern int probe_compile(uint32_t, uint32_t, const Step *, size_t, const char *,
                         const char *, void **, void **);
extern void probe_release(void *);
#endif

static ZxValue invoke(ZxRuntime *, size_t, const ZxValue *, size_t);
#include "kernels.inc"
#define COUNT (sizeof kernels / sizeof *kernels)
static int profile;

static Scalar *resolve(ZxValue value) {
  if (value.type == ZX_FUNCTION && value.heap->builtin == ZX_HEAP_CLOSURE &&
      !value.heap->length) {
    for (size_t i = 0; i < COUNT; ++i) {
      if (!kernels[i].kind && kernels[i].id == value.heap->function) {
        return (Scalar *)kernels[i].entry;
      }
    }
  }
  zx_error("probe requires an admitted (f64, f64) scalar closure");
}

static ZxValue invoke(ZxRuntime *r, size_t index, const ZxValue *args, size_t argc) {
  Kernel *k = &kernels[index];
  int indirect = k->kind == 1 && k->module == UINT32_MAX;
  if (argc != (size_t)(2 + indirect) || args[argc - 1].type != ZX_NUMBER ||
      (k->kind != 2 && args[indirect].type != ZX_NUMBER)) {
    zx_error("probe argument mismatch in function %u", k->id);
  }
  if (profile) {
    ++k->calls;
  }
  double y = args[argc - 1].number;
  if (k->kind == 2) {
    size_t length = 0;
    int kind = 0;
    if (!zx_buffer_attached(zx_view_storage(args[0]))) {
      zx_error("probe requires an attached buffer");
    }
    const unsigned char *data = zx_numeric_elements(args[0], &kind, &length);
    if (kind != ZX_TA_U8 || (!data && length)) {
      zx_error("probe requires a Uint8Array");
    }
    /* Scan kernels can neither call out nor mutate the borrowed storage. */
    unsigned char failed = 0;
    double result = ((Scan *)k->entry)(data, length, y, &failed);
    if (failed) {
      zx_error("probe byte index outside admitted range");
    }
    return zx_number(result);
  }
  double x = args[indirect].number;
  if (k->kind == 1) {
    ZxValue fn = indirect ? args[0] : *zx_module_slot(r, k->module, k->slot);
    return zx_number(((Caller *)k->entry)(resolve(fn), x, y));
  }
  return zx_number(((Scalar *)k->entry)(x, y));
}

__attribute__((visibility("default"))) int
zx_bind_aot_v2(ZxRuntime *r, const char *digest, const uint32_t *layout, size_t bytes) {
  if (!zx_bind_control(r, digest, layout, bytes)) {
    return 0;
  }
  profile = getenv("ZX_PROBE_PROFILE") != NULL;
#ifdef PROBE_JIT
  for (size_t i = 0; i < COUNT; ++i) {
    Kernel *k = &kernels[i];
    if (!probe_compile(k->id, k->kind, k->steps, k->count, NULL, NULL, &k->entry,
                       &k->handle)) {
      return 0;
    }
  }
#endif
  for (size_t i = 0; i < COUNT; ++i) {
    Kernel *k = &kernels[i];
    r->program.functions[k->id].native = k->wrapper;
    r->program.functions[k->id].numeric = NULL;
  }
  return 1;
}

__attribute__((destructor)) static void close_probe(void) {
  for (size_t i = 0; i < COUNT; ++i) {
    Kernel *k = &kernels[i];
    if (profile) {
      fprintf(stderr, "probe\t%u\t%zu\n", k->id, k->calls);
    }
#ifdef PROBE_JIT
    probe_release(k->handle);
#endif
  }
}
