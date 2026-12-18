#ifndef ZIRAN_ZX_LOOPS_H
#define ZIRAN_ZX_LOOPS_H

#include "heap.h"
#include "opcodes.h"
#include "runtime.h"
#include "trace_batch.h"

/* At a back edge the scalar trace batcher can run the middle iterations of a
   proven-pure loop as one native step. Leave the final iteration to the
   interpreter so register lifetimes, the exit test and source location remain
   exactly as compiled. */
static int zx_loop_batch(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                         uint32_t top, uint32_t tail) {
  if (r->lua_debug_event) {
    return 0;
  }
  return zx_trace_batch(r, frame, top, tail);
}
#endif
