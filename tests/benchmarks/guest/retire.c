/* Observe the real provider instance and native entry with test-only linker
   wrapping. No provider API or guest grant exposes the child to the host. */
#include "zx/guest.h"
#include "zx/heap.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

static ZxRuntime *child;
static ZxGuest *guest;
static ZxValue pending;
static unsigned entered, returned;

ZxGuest *__real_zx_guest_open(ZxRuntime *, const char *);

ZxGuest *__wrap_zx_guest_open(ZxRuntime *r, const char *digest) {
  child = r;
  guest = __real_zx_guest_open(r, digest);
  return guest;
}

#ifdef ZIRAN_GUEST_LLVM
static uint32_t target;
static uintptr_t code;
uintptr_t __real_zx_guest_address(ZxGuest *, uint32_t);

uintptr_t __wrap_zx_guest_address(ZxGuest *g, uint32_t id) {
  uintptr_t address = __real_zx_guest_address(g, id);
  if (g == guest && id == target) {
    code = address;
  }
  return address;
}

static int mapped(void) {
  size_t page = (size_t)sysconf(_SC_PAGESIZE);
  unsigned char residency;
  assert(code);
  int rc = mincore((void *)(code / page * page), page, &residency);
  assert(rc == 0 || errno == ENOMEM);
  return rc == 0;
}
#endif

static ZxValue one(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_number(1);
}

static ZxValue hold(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  assert(r == child);
  ++entered;
  pending = zx_promise_new(r);
  ZxValue value = zx_await(r, pending);
  ++returned;
  return value;
}

void test_suspend(ZxRuntime *parent, ZxValue button, int resume) {
  assert(child && guest);
  ZxModule *module = &child->program.modules[child->program.root];
  char *name = zx_to_utf8(child, child->program.strings[module->id]);
  ZxValue fn = zx_export(child, name, "checkpoint");
  free(name);
  assert(fn.type == ZX_FUNCTION);
  entered = returned = 0;
  ZxValue live[] = {fn, zx_native_closure(child, one, NULL, 0), zx_void()};
  ZxRoots roots = {child->roots, live, 3};
  child->roots = &roots;
  zx_call(parent, button, NULL, 0);
  /* Exercise a dense burst of straight-line calls after the gate opens. */
  for (int i = 0; i < 64; ++i) {
    ZxValue value = zx_call(child, fn, &live[1], 1);
    assert(value.type == ZX_NUMBER && value.number == 42);
  }
  zx_guest_boundary(guest, child, 0);
#ifdef ZIRAN_GUEST_LLVM
  target = fn.heap->function;
  ZxFunction *body = child->program.functions + target;
  for (unsigned i = 0; i < 3000 && body->native != zx_guest_enter; ++i) {
    usleep(1000);
    zx_guest_boundary(guest, child, 0);
  }
  assert(body->native == zx_guest_enter);
  code = 0;
#endif
  live[1] = zx_native_closure(child, hold, NULL, 0);
  live[2] = zx_async_start(child, fn, &live[1], 1);
  assert(entered == 1 && returned == 0 && !zx_promise_settled(live[2]));
#ifdef ZIRAN_GUEST_LLVM
  assert(mapped());
#endif
  zx_collect(child);
  if (resume) {
    zx_guest_pressure();
    zx_guest_boundary(guest, child, 0);
#ifdef ZIRAN_GUEST_LLVM
    assert(body->native != zx_guest_enter && mapped());
#endif
    zx_promise_resolve(child, pending, zx_number(7));
    zx_async_pump(child);
    assert(zx_promise_settled(live[2]) && !zx_promise_rejected(live[2]));
    ZxValue result = zx_promise_value(live[2]);
    assert(result.type == ZX_NUMBER && result.number == 48);
  }
  child->roots = roots.parent;
}

void test_retired(int resumed) {
  assert(entered == 1 && returned == (unsigned)resumed);
#ifdef ZIRAN_GUEST_LLVM
  assert(!mapped());
#endif
  child = NULL;
  guest = NULL;
}
