#ifndef ZIRAN_PLATFORM_POSIX_TCC_H
#define ZIRAN_PLATFORM_POSIX_TCC_H

/* What GCC and Clang have without a header and TCC does not. Include this before
 * every source of a TCC build. TCC needs thread-local variables and atomic operations,
 * which it has since 0.9.28rc; tools/tcc.sh finds or builds such a version. */

#ifndef __TINYC__
#error "tcc.h is only for TCC builds"
#endif

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <features.h>
/* glibc removes every __attribute__, such as weak and packed, for a compiler that does
 * not claim to be GCC or Clang. TCC has these. */
#undef __attribute__
#include <float.h>
#include <math.h>
#include <stdatomic.h>

/* Its x86-64 and arm64 code computes in the type of the operands. */
#ifndef FLT_EVAL_METHOD
#define FLT_EVAL_METHOD 0
#endif

/* 0.0 / 0.0 has the sign bit on x86, and the NAN of other compilers has not. This one
 * cannot start a static variable, which would get the wrong sign. */
#undef NAN
#define NAN                                                                            \
  (((union {                                                                           \
     unsigned bits;                                                                    \
     float value;                                                                      \
   }){0x7fc00000u})                                                                    \
       .value)

#ifndef __atomic_exchange_n
#define __atomic_exchange_n(object, value, order)                                      \
  ({                                                                                   \
    __typeof__(*(object)) zx_tcc_next = (value), zx_tcc_last;                          \
    __atomic_exchange((object), &zx_tcc_next, &zx_tcc_last, (order));                  \
    zx_tcc_last;                                                                       \
  })
#endif
#ifndef __atomic_test_and_set
#define __atomic_test_and_set(object, order)                                           \
  __atomic_exchange_n((unsigned char *)(object), 1, (order))
#endif
#ifndef __atomic_clear
#define __atomic_clear(object, order)                                                  \
  __atomic_store_n((unsigned char *)(object), 0, (order))
#endif
#ifndef __atomic_always_lock_free
#define __atomic_always_lock_free(size, object) ((size) <= sizeof(void *))
#endif
#if defined(__i386__) || defined(__x86_64__)
#define __builtin_ia32_pause() __asm__ volatile("pause")
#endif

#endif
