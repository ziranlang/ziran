#ifndef ZIRAN_ZX_LUA_SCALAR_H
#define ZIRAN_ZX_LUA_SCALAR_H

#include "closure.h"
#include "heap.h"
#include "lua_ops.h"
#include "opcodes.h"
#include "runtime.h"
#include <string.h>

/* Small classifiers and decoders frequently see the same byte. Only cache
   functions whose inputs and optional leaf call are checked before reuse.
   Each entry contains a number or a boolean, never a GC reference. */
enum { ZX_SCALAR_SLOTS = 32, ZX_SCALAR_FIELDS = 12 };

/* Each byte has its own predicate result. Zero means unseen, one means
   false and two means true. Numbers share slots and use key + 1 as the
   tag, keeping zero available for an empty slot even for input zero. */
typedef struct {
  unsigned char truth[256];
  uint16_t tags[ZX_SCALAR_SLOTS];
  double values[ZX_SCALAR_SLOTS];
} ZxScalarResults;

typedef struct {
  uint32_t count, names[ZX_SCALAR_FIELDS];
  uint32_t callee; /* String index plus one, or zero for a leaf. */
  unsigned char returns_number, needs_number;
} ZxScalarFields;

typedef struct {
  ZxScalarFields fields;
  uint32_t function;
  size_t callee_hint;
  double numbers[ZX_SCALAR_FIELDS];
  size_t hints[ZX_SCALAR_FIELDS];
  ZxScalarResults results;
} ZxScalarCache;

/* A hit can satisfy a nested call in a pure region without publishing any
   new state. The caller has checked the closure, captures and byte key. */
static inline int zx_scalar_lookup(const ZxScalarResults *results, unsigned key,
                                   ZxValue *out) {
  unsigned truth = results->truth[key];
  if (truth) {
    *out = (ZxValue){ZX_BOOLEAN, .number = truth - 1};
    return 1;
  }
  unsigned slot = key % ZX_SCALAR_SLOTS;
  if (results->tags[slot] != key + 1) {
    return 0;
  }
  *out = (ZxValue){ZX_NUMBER, .number = results->values[slot]};
  return 1;
}

/* Forward-only control flow lets us intersect the definitely numeric registers
   at every join in one pass. The other possible values are nil and booleans.
   In particular no arithmetic operation can invoke a Lua metamethod. */
static inline int zx_scalar_analyze(const ZxFunction *f, ZxScalarFields *fields,
                                    int numeric_call) {
  *fields = (ZxScalarFields){.returns_number = 1, .needs_number = numeric_call};
  if (!f->code || f->result != ZX_RESULT_PACK || f->arity || f->locals ||
      f->captures > 2 || f->length < 2 || f->length > 96 || f->registers > 64) {
    return 0;
  }
  /* ZX01 reserves an undefined entry value before projecting the pack. */
  uint32_t first = f->code[0].op == ZX_OP_LUA_DEBUG_INFO;
  if (f->code[first].op == ZX_OP_UNDEFINED) {
    first++;
  }
  if (first >= f->length || f->code[first].op != ZX_OP_ARGUMENT ||
      f->code[first].args[1] != 0) {
    return 0;
  }
  uint64_t incoming[96];
  unsigned char reachable[96] = {1};
  incoming[0] = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    if (!reachable[i]) {
      continue;
    }
    const ZxInstruction *ins = f->code + i;
    const uint32_t *a = ins->args;
    uint64_t numbers = incoming[i];
    uint32_t next = i + 1, branch = next;
    int numeric = 0, write = 0;
    switch (ins->op) {
    case ZX_OP_LUA_DEBUG_INFO:
    case ZX_OP_LUA_DEBUG_SCOPE:
    case ZX_OP_LINE:
      break;
    case ZX_OP_CAPTURE_GET: {
      /* Only consider a single uninterrupted capture, literal, index
         sequence. No branch may bypass either operand definition. */
      if (a[1] != 0 || i + 2 >= f->length || reachable[i + 1] || reachable[i + 2] ||
          ins[1].op != ZX_OP_STRING || ins[2].op != ZX_OP_LUA_INDEX) {
        return 0;
      }
      const uint32_t *literal = ins[1].args, *field = ins[2].args;
      if (a[0] >= f->registers || literal[0] >= f->registers || a[0] == literal[0] ||
          field[1] != a[0] || field[2] != literal[0]) {
        return 0;
      }
      numbers &= ~((UINT64_C(1) << a[0]) | (UINT64_C(1) << literal[0]));
      /* A direct field call with one numeric argument. Neither the lookup nor
         the argument copy may be entered halfway through the sequence. */
      if (i + 4 < f->length && ins[3].op == ZX_OP_MOVE && ins[4].op == ZX_OP_LUA_CALL) {
        const uint32_t *move = ins[3].args, *call = ins[4].args;
        if (fields->callee || literal[1] == UINT32_MAX || reachable[i + 3] ||
            reachable[i + 4] || ins[4].count != 4 ||
            (call[1] & (ZX_LUA_KEEP | ZX_LUA_RECEIVER)) || call[2] != field[0] ||
            call[3] != move[0] || field[0] >= f->registers || move[0] >= f->registers ||
            move[0] == field[0] || move[1] >= f->registers || move[1] == field[0] ||
            !(numbers & (UINT64_C(1) << move[1]))) {
          return 0;
        }
        fields->callee = literal[1] + 1;
        numbers &= ~(UINT64_C(1) << field[0]);
        numbers |= UINT64_C(1) << move[0];
        a = call;
        next = branch = i + 5;
        write = 1;
        numeric = numeric_call;
        break;
      }
      uint32_t k = 0;
      while (k < fields->count && fields->names[k] != literal[1]) {
        k++;
      }
      if (k == fields->count) {
        if (k == ZX_SCALAR_FIELDS) {
          return 0;
        }
        fields->names[fields->count++] = literal[1];
      }
      a = field;
      next = branch = i + 3;
      write = numeric = 1;
      break;
    }
    case ZX_OP_LUA_TEST:
      write = 1;
      break;
    case ZX_OP_LUA_UNARY:
      if (a[1] != ZX_LUA_NOT) {
        return 0;
      }
      write = 1;
      break;
    case ZX_OP_ARGUMENT:
      if (a[1] != 0) {
        return 0;
      }
      /* fall through */
    case ZX_OP_NUMBER:
      write = numeric = 1;
      break;
    case ZX_OP_CLEAR:
      if (a[0] > f->registers || a[1] > f->registers - a[0]) {
        return 0;
      }
      for (uint32_t j = 0; j < a[1]; ++j) {
        numbers &= ~(UINT64_C(1) << (a[0] + j));
      }
      break;
    case ZX_OP_UNARY:
      if (a[1] != 0) {
        return 0;
      }
      /* fall through */
    case ZX_OP_UNDEFINED:
    case ZX_OP_BOOLEAN:
      write = 1;
      break;
    case ZX_OP_MOVE:
      if (a[1] >= f->registers) {
        return 0;
      }
      numeric = (numbers >> a[1]) & 1;
      write = 1;
      break;
    case ZX_OP_LUA_ARITH:
    case ZX_OP_LUA_COMPARE:
      if (a[2] >= f->registers || a[3] >= f->registers ||
          !(numbers & (UINT64_C(1) << a[2])) || !(numbers & (UINT64_C(1) << a[3]))) {
        return 0;
      }
      numeric = ins->op == ZX_OP_LUA_ARITH;
      /* Both operands are proven numbers. Division and floor modulo also
         produce numbers for zero divisors, without invoking Lua code. */
      if (a[1] > (numeric ? ZX_LUA_MOD : ZX_LUA_GE)) {
        return 0;
      }
      write = 1;
      break;
    case ZX_OP_BRANCH:
      branch = a[1];
      break;
    case ZX_OP_JUMP:
      next = branch = a[0];
      break;
    case ZX_OP_RETURN:
      if (a[0] >= f->registers) {
        return 0;
      }
      fields->returns_number &= (numbers >> a[0]) & 1;
      continue;
    default:
      return 0;
    }
    if (write) {
      if (a[0] >= f->registers) {
        return 0;
      }
      uint64_t bit = UINT64_C(1) << a[0];
      numbers = numeric ? numbers | bit : numbers & ~bit;
    }
    if (next >= f->length || branch <= i || branch >= f->length) {
      return 0;
    }
    incoming[next] = reachable[next] ? incoming[next] & numbers : numbers;
    reachable[next] = 1;
    if (branch != next) {
      incoming[branch] = reachable[branch] ? incoming[branch] & numbers : numbers;
      reachable[branch] = 1;
    }
  }
  return 1;
}

static inline int zx_scalar_function(const ZxFunction *f, ZxScalarFields *fields) {
  /* Only require a numeric leaf result when the caller uses it as a number. */
  return zx_scalar_analyze(f, fields, 0) ||
         (fields->callee && zx_scalar_analyze(f, fields, 1));
}

ZxValue *zx_table_field_slot(ZxValue, ZxValue, size_t *);

static inline ZxValue *zx_scalar_field(ZxRuntime *r, ZxValue table, uint32_t name,
                                       size_t *hint) {
  if (name >= r->program.string_count) {
    return NULL;
  }
  ZxValue key = r->program.strings[name];
  return key.type == ZX_STRING && key.heap->builtin == ZX_HEAP_BYTES
             ? zx_table_field_slot(table, key, hint)
             : NULL;
}

/* The caller owns a snapshot of both sets of fields. The leaf's own cache
   can change independently, including when another caller populates it.
   Keep no GC pointers and compare the precise bits, including signed zero. */
static inline int zx_scalar_valid(ZxRuntime *r, ZxHeap *fn, ZxScalarCache *cache) {
  const ZxScalarFields *fields = &cache->fields;
  unsigned slot = 0;
  while (fields->count || fields->callee) {
    if (!fn->length || fn->items[0].type != ZX_CELL) {
      return 0;
    }
    ZxValue table = fn->items[0].heap->items[0];
    if (table.type != ZX_TABLE || fields->count > ZX_SCALAR_FIELDS - slot) {
      return 0;
    }
    for (uint32_t i = 0; i < fields->count; i++, slot++) {
      ZxValue *field = zx_scalar_field(r, table, fields->names[i], &cache->hints[slot]);
      if (!field || field->type != ZX_NUMBER) {
        return 0;
      }
      if (memcmp(&field->number, &cache->numbers[slot], sizeof(double))) {
        memset(&cache->results, 0, sizeof cache->results);
        cache->numbers[slot] = field->number;
      }
    }
    if (!fields->callee) {
      break;
    }
    /* Account for both frames even inside a byte reader. Only an actual
       scalar leaf is eligible, so cycles and deeper calls stop here. */
    ZxValue *target =
        zx_scalar_field(r, table, fields->callee - 1, &cache->callee_hint);
    if (r->depth >= 510 || !target || target->type != ZX_FUNCTION ||
        target->heap->builtin != ZX_HEAP_CLOSURE ||
        r->program.functions[target->heap->function].result != ZX_RESULT_PACK) {
      return 0;
    }
    fn = target->heap;
    const ZxScalarCache *leaf = ((ZxClosureHeap *)fn)->scalar_cache;
    if (!leaf || leaf->fields.callee ||
        (fields->needs_number && !leaf->fields.returns_number)) {
      return 0;
    }
    if (cache->function != fn->function) {
      memset(&cache->results, 0, sizeof cache->results);
      cache->function = fn->function;
    }
    fields = &leaf->fields;
  }
  return 1;
}
#endif
