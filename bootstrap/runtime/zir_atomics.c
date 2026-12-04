/* Atomic operations on the scalar storage of the Ziran compiler. */
#include "ziran_bootstrap_runtime.h"
#include <limits.h>
#include <stddef.h>
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 32))
#include <sys/single_threaded.h>
#define S15_SINGLE_THREADED (__libc_single_threaded != 0)
#else
#define S15_SINGLE_THREADED 0
#endif

int S15FlagTake(void *flag)
{
    if (S15_SINGLE_THREADED) {
        int taken = __atomic_load_n((unsigned char *)flag, __ATOMIC_RELAXED) == __GCC_ATOMIC_TEST_AND_SET_TRUEVAL;
        __atomic_store_n((unsigned char *)flag, __GCC_ATOMIC_TEST_AND_SET_TRUEVAL, __ATOMIC_RELAXED);
        return taken;
    }
    return __atomic_test_and_set(flag, __ATOMIC_ACQUIRE);
}
void S15FlagClear(void *flag) { __atomic_clear(flag, __ATOMIC_RELEASE); }
int S15IntExchange(void *slot, int value)
{
    if (S15_SINGLE_THREADED) {
        int previous = __atomic_load_n((int *)slot, __ATOMIC_RELAXED);
        __atomic_store_n((int *)slot, value, __ATOMIC_RELAXED);
        return previous;
    }
    return __atomic_exchange_n((int *)slot, value, __ATOMIC_ACQUIRE);
}
void S15IntStore(void *slot, int value) { __atomic_store_n((int *)slot, value, __ATOMIC_RELEASE); }
int S15IntLoad(void *slot) { return __atomic_load_n((int *)slot, __ATOMIC_SEQ_CST); }
int S15IntAdd(void *slot, int value) { return __atomic_fetch_add((int *)slot, value, __ATOMIC_SEQ_CST); }
int S15IntCompare(void *slot, int *expected, int value)
{
    return __atomic_compare_exchange_n((int *)slot, expected, value, 0,
                                       __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}
size_t S15SizeAdd(void *slot, size_t value) { return __atomic_fetch_add((size_t *)slot, value, __ATOMIC_SEQ_CST); }
size_t S15SizeLoad(void *slot) { return __atomic_load_n((size_t *)slot, __ATOMIC_SEQ_CST); }

/* The instance whose host call this thread is running, for
 * BundleHostRenewSteps (cmd/compiler/runtime/zx_exec_instance.zi). */
static _Thread_local void *S15ThreadEngineSlot;
void *S15ThreadEngine(void) { return S15ThreadEngineSlot; }
void S15SetThreadEngine(void *engine) { S15ThreadEngineSlot = engine; }
