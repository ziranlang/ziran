#ifndef ZIRAN_ZX_BLOCK_LOOP_H
#define ZIRAN_ZX_BLOCK_LOOP_H

#include "ops03.h"

/* ZX03 reuses a register range across blocks and promotes private cells above
 * that range. Follow copies on the ascending path and give each computed value
 * a distinct temporary for the existing loop planners. Never rewrite the image
 * or the frame. The interpreter still executes the last iteration. */
enum { BLOCK_REGS = 128, BLOCK_OPS = 64, BLOCK_WORDS = 256 };

typedef struct {
  uint32_t value[BLOCK_REGS];
  uint8_t scratch[BLOCK_REGS];
  uint32_t n;
} BlockSlots;

static uint32_t block_value(const BlockSlots *slots, uint32_t reg) {
  return reg < slots->n ? slots->value[reg] : UINT32_MAX;
}

static void block_reset(BlockSlots *slots) {
  for (unsigned i = 0; i < slots->n; ++i) {
    slots->value[i] = slots->scratch[i] ? UINT32_MAX : i;
  }
}

/* The increment and the two header tests can load promoted cells via copies.
 * No copy on these paths may overwrite a live register. */
static const ZxInstruction *block_loads(BlockSlots *slots, const ZxInstruction *op,
                                        const ZxInstruction *end) {
  while (op < end && op->op == ZX_OP_MOVE) {
    uint32_t out = op->args[0];
    if (out >= slots->n || !slots->scratch[out]) {
      break;
    }
    slots->value[out] = block_value(slots, op->args[1]);
    op++;
  }
  return op;
}

/* A repeated traversal can only use bounds that are independent of the
 * enclosing counter. Evaluate its setup on private registers. A discarded
 * value may be copied but cannot supply a numeric bound or a table. */
static int block_bounds(ZxFrame *frame, const BlockSlots *slots, unsigned counter,
                        unsigned flag, const ZxInstruction *op,
                        const ZxInstruction *end, ZxValue *v) {
  for (unsigned i = 0; i < slots->n; ++i) {
    v[i] = slots->scratch[i] || i == counter || i == flag ? zx_void()
                                                          : frame->registers[i];
  }
  for (; op < end; ++op) {
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      continue;
    }
    const uint32_t *a = op->args;
    if (!op->count || a[0] >= slots->n || !slots->scratch[a[0]]) {
      return 0;
    }
    if (op->op == ZX_OP_MOVE && a[1] < slots->n) {
      v[a[0]] = v[a[1]];
    } else if (op->op == ZX_OP_NUMBER) {
      v[a[0]] = zx_number_bits(a[1] | (uint64_t)a[2] << 32);
    } else if (op->op == ZX_OP_LUA_FOR_NUMBER && a[1] < slots->n &&
               v[a[1]].type == ZX_NUMBER) {
      v[a[0]] = v[a[1]];
    } else if (op->op == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_LEN && a[2] < slots->n &&
               v[a[2]].type == ZX_TABLE &&
               zx_table_metatable(v[a[2]]).type == ZX_VOID) {
      v[a[0]] = zx_number((double)zx_table_length(v[a[2]]));
    } else if (op->op == ZX_OP_BINARY && a[1] == 10 && a[2] < slots->n &&
               a[3] < slots->n && v[a[2]].type == ZX_NUMBER &&
               v[a[3]].type == ZX_NUMBER) {
      v[a[0]] = zx_boolean(v[a[2]].number > v[a[3]].number);
    } else {
      return 0;
    }
  }
  return 1;
}

static int block_run(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                     uint32_t top, uint32_t tail, const BlockSlots *outer,
                     uint32_t repeats) {
  if (tail - top < 12 || tail - top > 2 * BLOCK_OPS || frame->nregisters > BLOCK_REGS ||
      code[tail - 1].op != ZX_OP_MOVE || code[tail - 2].op != ZX_OP_BINARY) {
    return 0;
  }
  const ZxInstruction *inc = code + tail - 2, *clear = inc - 1;
  while (clear > code + top && clear->op == ZX_OP_MOVE) {
    clear--;
  }
  if (clear->op != ZX_OP_CLEAR || clear <= code + top + 6) {
    return 0;
  }
  BlockSlots slots = {.n = frame->nregisters};
  uint32_t n = slots.n, base = clear->args[0], width = clear->args[1];
  if (!base || base >= n || width > n - base || frame->registers[0].type != ZX_VOID) {
    return 0;
  }
  memset(slots.scratch + base, 1, width);
  const ZxInstruction *end = clear;
  while (end > code + top && end[-1].op == ZX_OP_MOVE && !end[-1].args[1]) {
    uint32_t reg = (--end)->args[0];
    if (!reg || reg >= n) {
      return 0;
    }
    slots.scratch[reg] = 1;
  }
  block_reset(&slots);
  uint32_t counter = inc[1].args[0];
  if (counter >= n || slots.scratch[counter] || inc->args[1] != 0 ||
      inc->args[0] >= n || !slots.scratch[inc->args[0]] ||
      inc[1].args[1] != inc->args[0] || block_loads(&slots, clear + 1, inc) != inc ||
      block_value(&slots, inc->args[2]) != counter) {
    return 0;
  }
  uint32_t step = block_value(&slots, inc->args[3]);
  block_reset(&slots);
  const ZxInstruction *op = block_loads(&slots, code + top, end);
  if (op >= end || op->op != ZX_OP_BRANCH) {
    return 0;
  }
  uint32_t asc = block_value(&slots, op->args[0]);
  op = block_loads(&slots, op + 1, end);
  if (end - op < 3 || op->op != ZX_OP_BINARY || op->args[1] != 9 ||
      block_value(&slots, op->args[2]) != counter || op->args[0] >= n ||
      !slots.scratch[op->args[0]] || op[1].op != ZX_OP_MOVE ||
      op[1].args[1] != op->args[0] || op[2].op != ZX_OP_JUMP ||
      op[2].args[0] <= (uint32_t)(op - code) + 2 ||
      op[2].args[0] >= (uint32_t)(end - code)) {
    return 0;
  }
  uint32_t limit = block_value(&slots, op->args[3]), flag = op[1].args[0];
  if (asc >= n || step >= n || limit >= n || counter == limit || counter == step ||
      !flag || flag >= n || flag == asc || flag == counter || flag == step ||
      flag == limit) {
    return 0;
  }
  uint32_t test = flag;
  op = code + op[2].args[0];
  if (op->op == ZX_OP_MOVE && op->args[1] == flag && op->args[0] < n &&
      slots.scratch[op->args[0]]) {
    test = op->args[0];
    op++;
  }
  if (op >= end || op->op != ZX_OP_BRANCH || op->args[0] != test) {
    return 0;
  }
  ZxLoop loop = {.counter = counter, .step = step, .limit = limit};
  if (!loop_range(&loop, frame, asc)) {
    return 0;
  }
  if (outer) {
    /* No scratch register, condition or induction variable can escape the
       outer iteration. The inner exit must go straight to its cleanup. */
    if (!outer->scratch[counter] || !outer->scratch[flag] || loop.stride != 1 ||
        op->args[1] != tail + 1) {
      return 0;
    }
    for (unsigned i = 0; i < n; ++i) {
      if (slots.scratch[i] && !outer->scratch[i]) {
        return 0;
      }
    }
  } else if (end > op + 1 && end[-1].op == ZX_OP_JUMP) {
    uint32_t inner = end[-1].args[0], back = (uint32_t)(end - code) - 1;
    ZxValue values[BLOCK_REGS];
    ZxFrame shadow = {.registers = values, .nregisters = n};
    if (inner <= (uint32_t)(op - code) || inner >= back ||
        !block_bounds(frame, &slots, counter, flag, op + 1, code + inner, values) ||
        !block_run(r, &shadow, code, inner, back, &slots, loop.count)) {
      return 0;
    }
    frame->registers[counter].number += loop.count * loop.stride;
    return 1;
  }
  /* Any read of an uninitialized scratch slot, including the test result,
     must decline. The only live output allowed is a final reduction store. */
  block_reset(&slots);
  slots.value[flag] = UINT32_MAX;
  slots.value[counter] = n;
  ZxInstruction body[BLOCK_OPS];
  ZxChoice choice = {0};
  int rows = 0;
  uint32_t words[BLOCK_WORDS], used = 0, count = 0, next = n + 1;
  for (++op; op < end; ++op) {
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      continue;
    }
    if (count == BLOCK_OPS || !op->count || op->count > BLOCK_WORDS - used) {
      return 0;
    }
    uint32_t *a = words + used, dst = op->args[0];
    if (dst >= n) {
      return 0;
    }
    if (op->op == ZX_OP_MOVE && slots.scratch[dst]) {
      slots.value[dst] = block_value(&slots, op->args[1]);
      continue;
    }
    if (op->op == ZX_OP_BRANCH) {
      /* Follow only comparisons proved by a batch guard. Equality checks
         in a row take the fallthrough edge. A failed check replays that
         chunk with its original control flow and register layout. */
      if (!count || body[count - 1].op != ZX_OP_LUA_COMPARE ||
          body[count - 1].args[0] != slots.value[dst]) {
        return 0;
      }
      uint32_t cmp = body[count - 1].args[1];
      if (cmp == ZX_LUA_EQ) {
        rows = 1;
        continue;
      }
      if (op->args[1] != (uint32_t)(end - code) ||
          (cmp != ZX_LUA_NE && (rows || cmp != ZX_LUA_GT))) {
        return 0;
      }
      rows = cmp == ZX_LUA_NE;
      a[0] = slots.value[dst];
      /* Row tracing uses body-relative offsets. Series tracing includes
         the eight operations of the canonical loop header. */
      a[1] = count + 1 + (rows ? 0 : 8);
      body[count++] = (ZxInstruction){ZX_OP_BRANCH, 2, a};
      break;
    }
    if (op->op == ZX_OP_MOVE && op + 1 == end && dst && dst != counter && dst != step &&
        dst != limit && dst != asc && dst != flag) {
      a[0] = dst;
      a[1] = block_value(&slots, op->args[1]);
    } else {
      const char *roles = zx03_roles(op->op);
      if (!roles && op->op != ZX_OP_NUMBER && op->op != ZX_OP_STRING &&
          op->op != ZX_OP_LOCAL_GET && op->op != ZX_OP_CAPTURE_GET) {
        return 0;
      }
      unsigned first = !zx03_setter(op->op);
      for (unsigned j = first; j < op->count; ++j) {
        a[j] = op->args[j];
        if (roles && zx03_role(op->op, roles, j - first) == 'v') {
          a[j] = block_value(&slots, a[j]);
          if (a[j] == UINT32_MAX) {
            return 0;
          }
        }
      }
      if (first) {
        if (!slots.scratch[dst]) {
          return 0;
        }
        a[0] = slots.value[dst] = next++;
      }
    }
    body[count++] = (ZxInstruction){op->op, op->count, a};
    used += op->count;
    if (!rows && op->op == ZX_OP_LUA_COMPARE && end - op >= 4 &&
        end[-1].op == ZX_OP_LUA_SET_INDEX && end[-2].op == ZX_OP_MOVE &&
        end[-3].op == ZX_OP_MOVE) {
      /* Both paths can reuse the same block registers. Evaluate each path
         in its original layout, up to the final table and index loads. */
      const uint32_t *table = end[-3].args, *key = end[-2].args, *store = end[-1].args;
      if (count == BLOCK_OPS || table[0] != store[0] || key[0] != store[1] ||
          table[0] == key[0] || table[0] == store[2] || key[0] == store[2] ||
          table[0] < base || table[0] >= base + width || key[0] < base ||
          key[0] >= base + width || table[1] < base + width || key[1] < base + width ||
          block_value(&slots, key[1]) != n || block_value(&slots, table[1]) >= n ||
          BLOCK_WORDS - used < 3) {
        return 0;
      }
      choice =
          (ZxChoice){op, end - 3, (uint32_t)(op - code), base, base + width, store[2]};
      uint32_t *args = words + used;
      args[0] = slots.value[table[1]];
      args[1] = n;
      args[2] = store[2];
      body[count++] = (ZxInstruction){ZX_OP_LUA_SET_INDEX, 3, args};
      break;
    }
  }
  /* Physical inputs precede the virtual induction variable and results.
     The planners use the three bounds as the upper limit for invariants. */
  loop.counter = loop.step = loop.limit = loop.first_temp = n;
  loop.end_temp = next;
  loop.body = body;
  loop.end = body + count;
  if (outer) {
    /* Include the final inner row. Only the final outer iteration is
       replayed. The record planner validates every field before writing. */
    ++loop.count;
    return !rows && !choice.test && record_body(r, frame, &loop, &loop, repeats);
  }
  if (rows) {
    if (!loop_rows(r, frame, body, &loop)) {
      return 0;
    }
  } else if (!loop_progression(r, frame, &loop, choice.test ? &choice : NULL) &&
             (choice.test || (!loop_series(r, frame, &loop) &&
                              !loop_records(r, frame, body, &loop)))) {
    return 0;
  }
  frame->registers[counter].number += loop.count * loop.stride;
  return 1;
}

static int block_loop(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                      uint32_t top, uint32_t tail) {
  return block_run(r, frame, code, top, tail, NULL, 1);
}
#endif
