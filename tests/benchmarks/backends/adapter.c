/* The control binder verifies the exact image digest and local ABI before we
 * install any benchmark entry. Keep non-candidate functions in the C group. */
#define zx_bind_aot_v2 zx_bind_control
#include "bindings.c"
#undef zx_bind_aot_v2
#include "zx/numeric_views.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

typedef double Effect(void *, double, double);
typedef double Visitor(void *, Effect *, Effect *, Effect *, Effect *, double, double);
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
extern size_t probe_bytes(const void *);
#endif

static ZxValue invoke(ZxRuntime *, size_t, ZxValue, const ZxValue *, size_t);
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

/* The collector scans frame registers and locals. Compiled code receives no
 * raw array pointer. The callback can capture, mutate or throw the array and
 * the runtime unwinds this frame together with the caller on an exception. */
typedef struct {
  ZxRuntime *runtime;
  ZxFrame *frame;
} Activation;

static size_t allocations, callbacks, reads, exceptions, collections;

#ifdef PROBE_ADAPTIVE
static size_t retire_at, deferred, released, subsequent;
static int retiring;

/* This experiment admits one synchronous visitor on a single runtime thread.
 * Exceptions skip normal C returns, so check the runtime's live frame chain
 * at the next dispatch instead of decrementing a counter on normal return. */
static void drain_visitor(ZxRuntime *r, Kernel *k) {
  for (ZxFrame *f = r->frame; f; f = f->parent) {
    ZxValue fn = f->closure;
    if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_CLOSURE &&
        fn.heap->function == k->id) {
      ++deferred;
      return;
    }
  }
  probe_release(k->handle);
  k->handle = NULL;
  ++released;
}
#endif

static double make_pair(void *opaque, double x, double y) {
  Activation *a = opaque;
  ZxValue items[] = {zx_number(x), zx_number(y)};
  a->frame->registers[0] = zx_array(a->runtime, items, 2);
  if (profile && ++allocations % 257 == 1) {
    zx_collect(a->runtime);
    ++collections;
  }
  return 0;
}

static double number(ZxValue value) {
  if (value.type != ZX_NUMBER) {
    zx_error("expected numeric effect result");
  }
  return value.number;
}

static double callback(void *opaque, double y, double unused) {
  (void)unused;
  Activation *a = opaque;
  ZxValue args[] = {a->frame->registers[0], zx_number(y)};
  if (profile) {
    ++callbacks;
  }
#ifdef PROBE_ADAPTIVE
  if (retire_at && callbacks == retire_at) {
    /* Unpublish now. The native return address still belongs to the visitor. */
    kernels[0].entry = NULL;
    retiring = 1;
  }
  return number(zx_call_sync_closure(a->runtime, a->frame->locals[0], args, 2));
#else
  return number(zx_call(a->runtime, a->frame->locals[0], args, 2));
#endif
}

static double read_pair(void *opaque, double index, double unused) {
  (void)unused;
  Activation *a = opaque;
  if (profile) {
    ++reads;
  }
  return number(zx_get(a->runtime, a->frame->registers[0], zx_number(index)));
}

static double throw_pair(void *opaque, double x, double y) {
  (void)x;
  (void)y;
  Activation *a = opaque;
  if (profile) {
    ++exceptions;
  }
  zx_throw(a->runtime, a->frame->registers[0]);
}

#ifdef PROBE_ADAPTIVE
/* One synchronous variant in this single-runtime experiment. A changed
 * callback enters the general operation before allocating or calling out.
 * A recursive visit has its own frame. Never retire the code during reentry. */
static size_t cold, misses, promoted, compile_ns;
static uint32_t target;

static size_t now_ns(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts)) {
    zx_error("cannot read monotonic clock");
  }
  return (size_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static int specialized(ZxRuntime *r, Kernel *k, ZxValue fn) {
  if (retiring) {
    if (k->handle) {
      drain_visitor(r, k);
    }
    ++subsequent;
    return 0;
  }
  if (cold < 128) {
    ++cold;
    return 0;
  }
  if (fn.type != ZX_FUNCTION || fn.heap->builtin != ZX_HEAP_CLOSURE ||
      r->program.functions[fn.heap->function].result == ZX_RESULT_ASYNC ||
      (k->entry && target != fn.heap->function)) {
    ++misses;
    return 0;
  }
  if (!k->entry) {
    size_t start = now_ns();
    void *entry = NULL;
    if (!probe_compile(k->id, k->kind, k->steps, k->count, NULL, NULL, &entry,
                       &k->handle)) {
      zx_error("adaptive probe compilation failed");
    }
    compile_ns = now_ns() - start;
    target = fn.heap->function;
    k->entry = entry;
  }
  ++promoted;
  return 1;
}
#endif

static ZxValue invoke(ZxRuntime *r, size_t index, ZxValue closure, const ZxValue *args,
                      size_t argc) {
  Kernel *k = &kernels[index];
  int indirect = k->kind == 3 || (k->kind == 1 && k->module == UINT32_MAX);
  if (argc != (size_t)(2 + indirect) || args[argc - 1].type != ZX_NUMBER ||
      (k->kind != 2 && args[indirect].type != ZX_NUMBER)) {
    zx_error("probe argument mismatch in function %u", k->id);
  }
  if (profile) {
    ++k->calls;
  }
#ifdef PROBE_ADAPTIVE
  if (!specialized(r, k, args[0])) {
    return zx_interpret(r, closure, args, argc);
  }
#endif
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
  if (k->kind == 3) {
    ZxFrame frame = zx_native_frame(r, closure, args, argc, 1);
    r->frame = &frame;
    Activation activation = {r, &frame};
    double result = ((Visitor *)k->entry)(&activation, make_pair, callback, read_pair,
                                          throw_pair, x, y);
    return zx_return(r, &frame, zx_number(result));
  }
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
#ifdef PROBE_ADAPTIVE
  const char *request = getenv("ZX_PROBE_RETIRE");
  if (profile && request) {
    char *end;
    retire_at = strtoul(request, &end, 10);
    if (!retire_at || *end) {
      return 0;
    }
  }
  if (COUNT != 1 || kernels[0].kind != 3 || !r->program.functions[kernels[0].id].code ||
      kernels[0].count > 128) {
    return 0;
  }
#elif defined(PROBE_JIT)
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
#ifdef PROBE_ADAPTIVE
  int at_shutdown = kernels[0].handle != NULL;
  if (!retire_at && profile && at_shutdown) {
    fprintf(stderr, "tier\t%zu\t%zu\t%zu\t%zu\t%zu\n", cold, misses, promoted,
            compile_ns, probe_bytes(kernels[0].handle));
  }
#endif
  if (profile && allocations) {
    fprintf(stderr, "effects\t%zu\t%zu\t%zu\t%zu\t%zu\n", allocations, callbacks, reads,
            exceptions, collections);
  }
  for (size_t i = 0; i < COUNT; ++i) {
    Kernel *k = &kernels[i];
    if (profile) {
      fprintf(stderr, "probe\t%u\t%zu\n", k->id, k->calls);
    }
#ifdef PROBE_JIT
    if (k->handle) {
      probe_release(k->handle);
      k->handle = NULL;
    }
#endif
  }
#ifdef PROBE_ADAPTIVE
  if (retire_at) {
    fprintf(stderr, "retire\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%d\n", cold, misses,
            promoted, callbacks, deferred, subsequent, released, at_shutdown);
  }
#endif
}
