#ifndef ZIRAN_ZX_TRACE_COMPILER_H
#define ZIRAN_ZX_TRACE_COMPILER_H

#include "runtime.h"

#if defined(ZIRAN_POSIX_RUNNER) && defined(__linux__) && defined(__x86_64__) &&        \
    !defined(__ILP32__)
#define ZX_TRACE_X64 1
#include <sys/mman.h>
#include <inttypes.h>

/* One private code page per trace cache slot, on the root runtime's thread.
   A trace cannot suspend, call out, collect or replace another trace. */
enum {
  ZX_JIT_SLOTS = sizeof(((ZxRuntime *)0)->trace_sites) / sizeof(void *),
  ZX_JIT_THRESHOLD = 1024,
  ZX_JIT_BYTES = 4096,
  ZX_JIT_BUDGET = 32
};

typedef struct {
  void *page;
  unsigned heat, lookahead;
  int map_only, attempted;
} ZxLoopCode;

typedef struct {
  ZxRuntime *runtime;
  ZxLoopCode slots[ZX_JIT_SLOTS];
  void *output; /* Numeric appends, or borrowed slots followed by parsed numbers. */
  unsigned attempts, compiled, bytes;
  uint64_t compile_ns, entries, iterations;
} ZxLoopCompiler;

extern _Thread_local ZxLoopCompiler *zx_loop_compiler;

static inline void zx_jit_retire(ZxRuntime *r, size_t slot) {
  ZxLoopCompiler *compiler = zx_loop_compiler;
  if (compiler && compiler->runtime == r) {
    ZxLoopCode *code = compiler->slots + slot;
    if (code->page && munmap(code->page, ZX_JIT_BYTES)) {
      zx_error("cannot release ZX03 loop code");
    }
    *code = (ZxLoopCode){0};
  }
}
#endif
#endif
