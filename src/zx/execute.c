#include "heap.h"
#include "guarded.h"
#include "i32.h"
#include "typed.h"
#include "lua_fast.h"
#include "loops.h"
#include "byte_builder.h"
#ifdef ZIRAN_GUEST_PROFILE
#include "guest.h"
#endif

/* A compiled loop may see a different callable from the one predicted at
   build time. Reconstruct its logical register order only on a sampled miss.
   The trace cannot allocate VM objects, collect or call user code, so the
   native frame remains the only GC root throughout this operation. */
int zx_native_trace(ZxRuntime *r, ZxFrame *frame, unsigned top, unsigned tail,
                    const uint8_t *map, ZxValue *const *locals) {
  const ZxFunction *f = &r->program.functions[frame->closure.heap->function];
  if (r->lua_debug_event || !f->code || tail >= f->length || top >= tail ||
      f->registers > ZX_TRACE_REGS || frame->nregisters > f->registers) {
    return 0;
  }
  if (!map) {
    return zx_trace_batch(r, frame, top, tail);
  }
  ZxValue values[ZX_TRACE_REGS];
  ZxFrame view = *frame;
  view.registers = values;
  view.nregisters = f->registers;
  for (unsigned i = 0; i < view.nregisters; ++i) {
    unsigned slot = map[i];
    values[i] = slot < frame->nregisters ? frame->registers[slot]
                                         : *locals[slot - frame->nregisters];
  }
  if (!zx_trace_batch(r, &view, top, tail)) {
    return 0;
  }
  for (unsigned i = 0; i < view.nregisters; ++i) {
    unsigned slot = map[i];
    ZxValue *dest = slot < frame->nregisters ? frame->registers + slot
                                             : locals[slot - frame->nregisters];
    *dest = values[i];
  }
  return 1;
}

ZxValue zx_interpret(ZxRuntime *r, ZxValue closure, const ZxValue *args, size_t argc) {
  const uint32_t index = closure.heap->function;
#ifdef ZIRAN_GUEST_PROFILE
  ZxGuest *guest = r->guest_parent ? zx_guest_state(r) : NULL;
  if (guest) {
    zx_guest_hit(guest, index, 0);
  }
#endif
  const ZxFunction *function = &r->program.functions[index];
  ZxFrame frame;
  if (!function->arity) {
    zx_enter_untyped(r, &frame, closure, args, argc, function->registers,
                     function->locals, 0);
  } else {
    frame = zx_native_frame(r, closure, args, argc, function->registers);
  }
  r->frame = &frame;
  uint64_t declined_loops = 0;
  uint8_t declined_edges = 0;
  uint64_t final_iterations = 0;
  uint32_t hot_top = UINT32_MAX, hot_tail = UINT32_MAX;
#define R(i) (*zx_frame_register(&frame, (i)))
#define S(i)                                                                           \
  ((i) < r->program.string_count ? r->program.strings[(i)]                             \
                                 : (zx_error("bad string reference"), zx_void()))
#define ZX_VALUE_COUNT(first, step)                                                    \
  (count > (first) ? 1 + (count - 1 - (first)) / (step) : 0)
#define ZX_COUNT(name) name##_count
#define ZX_VALUES(name, read, first, step)                                             \
  size_t ZX_COUNT(name) = ZX_VALUE_COUNT(first, step);                                 \
  ZxValue name[ZX_COUNT(name) ? ZX_COUNT(name) : 1];                                   \
  for (size_t i = 0; i < ZX_COUNT(name); i++)                                          \
  name[i] = read(a[(first) + i * (step)])
  /* loadstring may move the function table, but an active closure keeps its
     own instruction buffer alive for the duration of the call. */
  const ZxInstruction *code = r->program.functions[index].code;
  uint32_t length = r->program.functions[index].length;
  for (uint32_t pc = 0; pc < length; pc++) {
    zx_heap_safepoint(r);
    const ZxInstruction *instruction = &code[pc];
    const uint32_t *a = instruction->args;
    size_t count = instruction->count;
    /* Enter the last successful scalar loop on its first trip as well.
       A colliding site or a failed guard resumes at this same instruction. */
    if (pc == hot_top && !zx_trace_enter(r, &frame, index, hot_top, hot_tail)) {
      hot_top = hot_tail = UINT32_MAX;
    }
    if (instruction->op == ZX_OP_JUMP && a[0] < pc && pc != hot_tail) {
#ifdef ZIRAN_GUEST_PROFILE
      if (guest) {
        zx_guest_hit(guest, index, 1);
      }
#endif
      /* A collision only declines an optimization in this call. */
      uint64_t bit = UINT64_C(1) << (pc & 63);
      if (final_iterations & bit) {
        final_iterations &= ~bit;
      } else if (declined_loops & bit) {
        /* A missing key, growing map or changed element type can stop a
           batch early. Periodically reconsider hot paths after ordinary
           execution has handled those operations, without planning on every
           backedge of an unsupported loop. */
        if (++declined_edges == 0) {
          declined_loops = 0;
        }
      } else {
        int batch =
            zx_loop_batch(r, &frame, r->program.functions[index].code, a[0], pc);
        if (batch == ZX_TRACE_COMMITTED) {
          hot_top = a[0];
          hot_tail = pc;
        } else if (batch) {
          final_iterations |= bit;
        } else {
          declined_loops |= bit;
        }
      }
    }
    /* These prefixes cannot allocate or call user code. Keep the debug
       location visible to errors, but dispatch the next operation directly. */
    if (instruction->op == ZX_OP_LUA_DEBUG_SCOPE && !r->lua_debug_event) {
      while (pc + 1 < r->program.functions[index].length &&
             instruction[1].op == ZX_OP_LUA_DEBUG_SCOPE) {
        instruction++;
        pc++;
      }
      frame.line = instruction->args[0];
      frame.debug_scope = instruction->args;
      frame.debug_count = instruction->count;
      continue;
    }
    if (instruction->op == ZX_OP_STRING &&
        pc + 1 < r->program.functions[index].length &&
        instruction[1].op == ZX_OP_LUA_INDEX) {
      R(a[0]) = S(a[1]);
      a = instruction[1].args;
      R(a[0]) = zx_lua_fetch(r, R(a[1]), R(a[2]), a[3]);
      pc++;
      continue;
    }
    if (instruction->op == ZX_OP_LUA_TABLE && count == 3 && !a[1] && !a[2]) {
      ZxValue result;
      if (zx_byte_builder(r, &frame, &r->program.functions[index], pc, &result)) {
        return zx_debug_return(r, &frame, result);
      }
    }
    switch (instruction->op) {
#define ZX_INSTRUCTION(name, number, operands, ...)                                    \
  case number:                                                                         \
    __VA_ARGS__ break;
#include "instructions.def"
#undef ZX_INSTRUCTION
    default:
      zx_error("unknown instruction");
    }
  }
  zx_error("function has no return");
#undef R
#undef S
#undef ZX_VALUES
#undef ZX_COUNT
#undef ZX_VALUE_COUNT
}
