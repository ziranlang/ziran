#ifndef ZIRAN_ZX_BYTE_MAP_H
#define ZIRAN_ZX_BYTE_MAP_H

#include "heap.h"
#include "opcodes.h"
#include <math.h>
#include <string.h>

/* A numeric callback whose outputs each depend on just one normalized byte
 * can be evaluated as a set of independent byte maps. Reject control flow,
 * captures, calls, dependence on other arguments and observable debug hooks.
 * The language-neutral image carries the arithmetic as typed BINARY ops and
 * the multi-value return as the ziran/lua values entry call. */
typedef struct {
  unsigned source;
  uint8_t bytes[256];
} ZxByteMap;

static inline int zx_byte_map_values_slot(const ZxRuntime *r, uint32_t module,
                                          uint32_t slot) {
  if (module >= r->program.module_count || slot >= r->program.modules[module].slots) {
    return 0;
  }
  const ZxModule *m = &r->program.modules[module];
  for (uint32_t i = 0; i < m->export_count; i++) {
    char *name = zx_to_utf8((ZxRuntime *)r, r->program.strings[m->exports[i].name]);
    int match = !strcmp(name, "values");
    free(name);
    if (match) {
      return m->exports[i].slot == slot;
    }
  }
  return 0;
}

static inline int zx_byte_map(ZxRuntime *r, ZxValue fn, unsigned first, unsigned count,
                              ZxByteMap *maps, uint8_t (*encode)(double)) {
  if (r->lua_debug_event || fn.type != ZX_FUNCTION ||
      fn.heap->builtin != ZX_HEAP_CLOSURE ||
      fn.heap->function >= r->program.function_count) {
    return 0;
  }
  const ZxFunction *f = &r->program.functions[fn.heap->function];

  enum { MAX_SLOTS = 64 };

  if (f->result != ZX_RESULT_PACK || f->native || f->registers > MAX_SLOTS ||
      !f->code) {
    return 0;
  }
  /* A zero dependency denotes a constant. Each positive number identifies a
     distinct input. Unknown slots and unrelated arguments cannot be read. */
  unsigned sources[MAX_SLOTS];
  memset(sources, 255, sizeof sources);
  const ZxInstruction *returns = NULL;
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *op = f->code + pc;
    const uint32_t *a = op->args;
    if (op->op == ZX_OP_LINE) {
      /* Line records carry error and debug positions only; their argument
         is a source line, never a register. */
      continue;
    }
    if (!op->count || a[0] >= f->registers) {
      return 0;
    }
    if (op->op == ZX_OP_CALL && op->count == count + 2 && pc + 1 < f->length &&
        op[1].op == ZX_OP_RETURN && op[1].args[0] == a[0] &&
        a[1] < f->registers) {
      /* The packing call itself must be the library's values entry. */
      const ZxInstruction *load = NULL;
      for (const ZxInstruction *p = f->code; p < op; p++) {
        if (p->op == ZX_OP_GLOBAL_GET && p->args[0] == a[1] && p->count >= 3) {
          load = p;
        }
      }
      if (!load ||
          !zx_byte_map_values_slot(r, load->args[1], load->args[2])) {
        return 0;
      }
      for (unsigned i = 0; i < count; i++) {
        if (a[i + 2] >= f->registers || sources[a[i + 2]] > count) {
          return 0;
        }
        unsigned dep = sources[a[i + 2]];
        maps[i].source = dep ? dep - 1 : 0;
      }
      returns = op;
      break;
    }
    if (op->op == ZX_OP_UNDEFINED) {
      /* The ZX01 entry block materializes nil for empty locals. It is
         never a numeric constant, even if the slot previously held one. */
      sources[a[0]] = UINT32_MAX;
    } else if (op->op == ZX_OP_ARGUMENT && a[1] < first + count) {
      sources[a[0]] = a[1] < first ? UINT32_MAX : a[1] - first + 1;
    } else if (op->op == ZX_OP_NUMBER) {
      sources[a[0]] = 0;
    } else if (op->op == ZX_OP_MOVE && a[1] < f->registers) {
      sources[a[0]] = sources[a[1]];
    } else if (op->op == ZX_OP_BINARY && a[1] <= 3 && a[2] < f->registers &&
               a[3] < f->registers) {
      unsigned x = sources[a[2]], y = sources[a[3]];
      if (x > count || y > count || (x && y && x != y)) {
        return 0;
      }
      sources[a[0]] = x ? x : y;
    } else {
      return 0;
    }
  }
  if (!returns) {
    return 0;
  }
  for (unsigned byte = 0; byte < 256; byte++) {
    double values[MAX_SLOTS] = {0};
    for (const ZxInstruction *op = f->code; op < returns; op++) {
      const uint32_t *a = op->args;
      switch (op->op) {
      case ZX_OP_ARGUMENT:
        values[a[0]] = byte / 255.0;
        break;
      case ZX_OP_MOVE:
        values[a[0]] = values[a[1]];
        break;
      case ZX_OP_NUMBER: {
        uint64_t bits = a[1] | (uint64_t)a[2] << 32;
        memcpy(values + a[0], &bits, sizeof bits);
        break;
      }
      case ZX_OP_BINARY: {
        double x = values[a[2]], y = values[a[3]];
        switch (a[1]) {
        case 0:
          values[a[0]] = x + y;
          break;
        case 1:
          values[a[0]] = x - y;
          break;
        case 2:
          values[a[0]] = x * y;
          break;
        case 3:
          values[a[0]] = x / y;
          break;
        }
        break;
      }
      }
    }
    for (unsigned i = 0; i < count; i++) {
      double value = values[returns->args[2 + i]];
      if (!isfinite(value)) {
        return 0;
      }
      maps[i].bytes[byte] = encode(value);
    }
  }
  return 1;
}
#endif
