#include "atomic_ops.h"

/* Arithmetic uses unsigned words so wraparound is defined. The original
 * contents are decoded through the typed array's signed or BigInt view. */
#define ZX_ATOMIC_WORD(bits)                                                           \
  static uint64_t atomic_word##bits(void *address, int op, uint64_t x, uint64_t y) {   \
    uint##bits##_t *word = address, expected = (uint##bits##_t)x;                      \
    switch (op) {                                                                      \
    case ZX_ATOM_LOAD:                                                                 \
      return __atomic_load_n(word, __ATOMIC_SEQ_CST);                                  \
    case ZX_ATOM_STORE:                                                                \
      __atomic_store_n(word, x, __ATOMIC_SEQ_CST);                                     \
      return x;                                                                        \
    case ZX_ATOM_ADD:                                                                  \
      return __atomic_fetch_add(word, x, __ATOMIC_SEQ_CST);                            \
    case ZX_ATOM_SUB:                                                                  \
      return __atomic_fetch_sub(word, x, __ATOMIC_SEQ_CST);                            \
    case ZX_ATOM_AND:                                                                  \
      return __atomic_fetch_and(word, x, __ATOMIC_SEQ_CST);                            \
    case ZX_ATOM_OR:                                                                   \
      return __atomic_fetch_or(word, x, __ATOMIC_SEQ_CST);                             \
    case ZX_ATOM_XOR:                                                                  \
      return __atomic_fetch_xor(word, x, __ATOMIC_SEQ_CST);                            \
    case ZX_ATOM_EXCHANGE:                                                             \
      return __atomic_exchange_n(word, x, __ATOMIC_SEQ_CST);                           \
    case ZX_ATOM_COMPARE:                                                              \
      __atomic_compare_exchange_n(word, &expected, y, 0, __ATOMIC_SEQ_CST,             \
                                  __ATOMIC_SEQ_CST);                                   \
      return expected;                                                                 \
    default:                                                                           \
      zx_error("invalid atomic operation");                                            \
    }                                                                                  \
  }
ZX_ATOMIC_WORD(8)
ZX_ATOMIC_WORD(16)
ZX_ATOMIC_WORD(32)
ZX_ATOMIC_WORD(64)
#undef ZX_ATOMIC_WORD

static int atomic_matches(void *address, unsigned width, uint64_t expected) {
  return width == 4 ? atomic_word32(address, ZX_ATOM_LOAD, 0, 0) == (uint32_t)expected
                    : atomic_word64(address, ZX_ATOM_LOAD, 0, 0) == expected;
}

/* Serialize compare-and-park with notification. A 64-bit wait compares
 * the entire value and all aliases key the queue by backing address. */
#if defined(__linux__) && !defined(ZX_PORTABLE)
#include <pthread.h>
#include <errno.h>

typedef struct AtomicSleeper {
  void *address;
  pthread_cond_t wake;
  int notified;
  struct AtomicSleeper *next;
} AtomicSleeper;

static pthread_mutex_t atomic_lock = PTHREAD_MUTEX_INITIALIZER;
static AtomicSleeper *atomic_sleepers;

static unsigned atomic_signal(void *address, unsigned count) {
  unsigned n = 0;
  pthread_mutex_lock(&atomic_lock);
  for (AtomicSleeper *s = atomic_sleepers; s && n < count; s = s->next) {
    if (s->address == address && !s->notified) {
      s->notified = 1;
      pthread_cond_signal(&s->wake);
      n++;
    }
  }
  pthread_mutex_unlock(&atomic_lock);
  return n;
}

static const char *atomic_sleep(void *address, unsigned width, uint64_t expected,
                                double timeout) {
  struct timespec until = {0};
  if (isfinite(timeout)) {
    clock_gettime(CLOCK_REALTIME, &until);
    double seconds = floor(timeout / 1000);
    until.tv_sec += (time_t)fmin(seconds, 2147483647);
    until.tv_nsec += (long)(fmod(timeout, 1000) * 1000000);
    if (until.tv_nsec >= 1000000000) {
      until.tv_sec++;
      until.tv_nsec -= 1000000000;
    }
  }
  AtomicSleeper sleeper = {.address = address, .wake = PTHREAD_COND_INITIALIZER};
  pthread_mutex_lock(&atomic_lock);
  if (!atomic_matches(address, width, expected)) {
    pthread_mutex_unlock(&atomic_lock);
    pthread_cond_destroy(&sleeper.wake);
    return "not-equal";
  }
  AtomicSleeper **tail = &atomic_sleepers;
  while (*tail) {
    tail = &(*tail)->next;
  }
  *tail = &sleeper;
  int status = 0;
  while (!sleeper.notified && !status) {
    status = isfinite(timeout)
                 ? pthread_cond_timedwait(&sleeper.wake, &atomic_lock, &until)
                 : pthread_cond_wait(&sleeper.wake, &atomic_lock);
  }
  AtomicSleeper **slot = &atomic_sleepers;
  while (*slot != &sleeper) {
    slot = &(*slot)->next;
  }
  *slot = sleeper.next;
  pthread_mutex_unlock(&atomic_lock);
  pthread_cond_destroy(&sleeper.wake);
  if (status && status != ETIMEDOUT) {
    zx_error("atomic wait failed");
  }
  return sleeper.notified ? "ok" : "timed-out";
}
#endif

#ifndef ZX_NO_ASYNC
static double atomic_time(void) {
  struct timespec t;
#ifdef ZX_PORTABLE
  timespec_get(&t, TIME_UTC);
#else
  clock_gettime(CLOCK_MONOTONIC, &t);
#endif
  return (double)t.tv_sec * 1000 + t.tv_nsec / 1000000.0;
}

/* The runtime traces each pending [buffer, byte offset, deadline, promise].
 * Remove expired or notified entries without disturbing FIFO order. */
static unsigned atomic_wake(ZxRuntime *r, NumericBuffer *target, size_t offset,
                            unsigned count) {
  if (r->atomic_waiters.type != ZX_ARRAY || !r->atomic_waiters.heap->length) {
    return 0;
  }
  ZxHeap *queue = r->atomic_waiters.heap;
  size_t kept = 0;
  unsigned woken = 0;
  double now = atomic_time();
  for (size_t i = 0; i < queue->length; i++) {
    ZxValue item = queue->items[i];
    ZxValue *entry = item.heap->items;
    int expired = now >= entry[2].number;
    if (!expired && (woken >= count || as_buffer(entry[0]) != target ||
                     (size_t)entry[1].number != offset)) {
      queue->items[kept++] = item;
      continue;
    }
    if (!expired) {
      woken++;
    }
    zx_promise_resolve(r, entry[3], zx_utf8(r, expired ? "timed-out" : "ok"));
  }
  queue->length = kept;
  return woken;
}

static void atomic_advance(void *runtime) {
  atomic_wake(runtime, NULL, 0, 0);
}

static ZxValue atomic_park(ZxRuntime *r, ZxValue buffer, size_t offset,
                           double timeout) {
  if (r->atomic_waiters.type == ZX_VOID) {
    r->atomic_waiters = zx_array(r, NULL, 0);
    zx_async_advance(r, atomic_advance, r, NULL);
  }
  ZxValue entry[] = {buffer, zx_number(offset), zx_number(atomic_time() + timeout),
                     zx_promise_new(r)};
  zx_set(r, r->atomic_waiters, zx_number(r->atomic_waiters.heap->length),
         zx_array(r, entry, 4));
  return entry[3];
}
#endif

static uint64_t atomic_operand(ZxRuntime *r, ZxValue arg, int big, ZxValue *converted) {
  if (big) {
    if (!big_data(arg)) {
      property_error(r, "BigInt atomics require a BigInt operand");
    }
    *converted = arg;
    return big_low64(big_data(arg));
  }
  if (big_data(arg)) {
    property_error(r, "numeric atomics require a numeric operand");
  }
  double x = trunc(zx_builtin_number(r, &arg, 1).number);
  if (isnan(x) || x == 0) {
    x = 0;
  }
  *converted = zx_number(x);
  return uint32(x);
}

static ZxValue atomic_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  int op = (int)fn.heap->items[0].number;
  if (op == ZX_ATOM_PAUSE) {
    if (n && args[0].type != ZX_VOID &&
        (args[0].type != ZX_NUMBER || !isfinite(args[0].number) ||
         trunc(args[0].number) != args[0].number)) {
      property_error(r, "pause requires an integer hint");
    }
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ volatile("yield");
#else
    __atomic_signal_fence(__ATOMIC_SEQ_CST);
#endif
    return zx_void();
  }
  if (op == ZX_ATOM_LOCK_FREE) {
    double size = n ? trunc(zx_builtin_number(r, args, 1).number) : 0;
    return zx_boolean((size == 1 && __atomic_always_lock_free(1, 0)) ||
                      (size == 2 && __atomic_always_lock_free(2, 0)) ||
                      (size == 4 && __atomic_always_lock_free(4, 0)) ||
                      (size == 8 && __atomic_always_lock_free(8, 0)));
  }
  NumericView *view = n ? as_view(args[0]) : NULL;
  if (!view || !atomic_integer_view(view->kind) || !refresh_view(view)) {
    property_error(r, "expected an attached integer typed array");
  }
  int wait = op == ZX_ATOM_WAIT || op == ZX_ATOM_ASYNC;
  NumericBuffer *b = as_buffer(view->buffer);
  if ((wait || op == ZX_ATOM_NOTIFY) && view->kind != ZX_TA_I32 &&
      view->kind != ZX_TA_BIG_I64) {
    property_error(r, "expected an Int32Array or BigInt64Array");
  }
  if (wait && !b->shareable && !b->shared) {
    property_error(r, "wait requires shared memory");
  }
  double index = n >= 2 ? trunc(zx_builtin_number(r, args + 1, 1).number) : 0;
  if (isnan(index)) {
    index = 0;
  }
  if (index < 0 || index >= view->length) {
    ZxValue msg = zx_utf8(r, "invalid atomic index");
    zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &msg, 1));
  }
  unsigned width = view->width;
  size_t delta = (size_t)index * width;
  void *address = view_bytes(view) + delta;
  if (op == ZX_ATOM_NOTIFY) {
    if (!b->shareable && !b->shared) {
      return zx_number(0);
    }
    double requested = n < 3 || args[2].type == ZX_VOID
                           ? INFINITY
                           : trunc(zx_builtin_number(r, args + 2, 1).number);
    unsigned count = (unsigned)fmin(UINT_MAX, fmax(0, requested)), woken = 0;
    if (!count) {
      return zx_number(0);
    }
#ifndef ZX_NO_ASYNC
    woken = atomic_wake(r, b, view->offset + delta, count);
#endif
#if defined(__linux__) && !defined(ZX_PORTABLE)
    if (woken < count) {
      woken += atomic_signal(address, count - woken);
    }
#endif
    return zx_number(woken);
  }
  ZxValue value = zx_void(), replacement = zx_void();
  uint64_t x = 0, y = 0;
  if (op != ZX_ATOM_LOAD) {
    x = atomic_operand(r, n > 2 ? args[2] : zx_void(), width == 8, &value);
  }
  if (op == ZX_ATOM_COMPARE) {
    y = atomic_operand(r, n > 3 ? args[3] : zx_void(), width == 8, &replacement);
  }
  if (wait) {
    double timeout = n > 3 ? zx_builtin_number(r, args + 3, 1).number : NAN;
    if (isnan(timeout)) {
      timeout = INFINITY;
    }
    const char *status = !atomic_matches(address, width, x) ? "not-equal"
                         : timeout <= 0                     ? "timed-out"
                                                            : NULL;
    if (op == ZX_ATOM_WAIT) {
#if defined(__linux__) && !defined(ZX_PORTABLE)
      if (!status) {
        status = atomic_sleep(address, width, x, timeout);
      }
#else
      if (!status) {
        property_error(r, "blocking waits unavailable on this host");
      }
#endif
      return zx_utf8(r, status);
    }
    ZxValue result = zx_void();
    if (status) {
      result = zx_utf8(r, status);
    }
#ifndef ZX_NO_ASYNC
    else {
      result = atomic_park(r, view->buffer, view->offset + delta, timeout);
    }
#else
    else {
      property_error(r, "asynchronous waits unavailable on this host");
    }
#endif
    ZxValue keys[] = {zx_utf8(r, "async"), zx_utf8(r, "value")},
            values[] = {zx_boolean(!status), result};
    return zx_object(r, keys, values, 2);
  }
  uint64_t old = width == 1   ? atomic_word8(address, op, x, y)
                 : width == 2 ? atomic_word16(address, op, x, y)
                 : width == 4 ? atomic_word32(address, op, x, y)
                              : atomic_word64(address, op, x, y);
  if (op == ZX_ATOM_STORE) {
    return value;
  }
  if (width == 8) {
    int negative = view->kind == ZX_TA_BIG_I64 && (old >> 63);
    return big_value(r, big_parts(negative ? 0 - old : old, negative));
  }
  if (view->kind == ZX_TA_I8) {
    return zx_number((int)old - (old >= 128 ? 256 : 0));
  }
  if (view->kind == ZX_TA_I16) {
    return zx_number((int)old - (old >= 32768 ? 65536 : 0));
  }
  if (view->kind == ZX_TA_I32) {
    return zx_number(signed32((uint32_t)old));
  }
  return zx_number((double)old);
}

static ZxValue atomics_namespace(ZxRuntime *r) {
  if (r->atomics.type == ZX_VOID) {
    r->atomics = zx_object(r, NULL, NULL, 0);
    for (int i = 0; i < ZX_ATOM_COUNT; i++) {
      ZxValue id = zx_number(i);
      zx_set(r, r->atomics, zx_utf8(r, atomic_names[i]),
             zx_native_closure(r, atomic_method, &id, 1));
    }
  }
  return r->atomics;
}
