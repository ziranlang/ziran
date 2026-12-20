#ifndef ZIRAN_ZX_PACKED_LEAF_H
#define ZIRAN_ZX_PACKED_LEAF_H
#include "guarded.h"
#include "opcodes.h"

/* Bounded arithmetic on ordinary arguments and guarded receiver fields. */
enum {
  ZX_PACK_ARGS = 8,
  ZX_PACK_FIELDS = 4,
  ZX_PACK_INPUTS = ZX_PACK_ARGS + ZX_PACK_FIELDS,
  ZX_PACK_STEPS = 32,
  ZX_PACK_REGS = 96,
  ZX_PACK_CONST = 64
};

typedef struct {
  uint64_t bits;
  unsigned char op, left, right;
} ZxPackStep;

typedef struct {
  unsigned arity, count, result, type;
  /* Numeric fields follow positional inputs. Track each final assignment
     separately so reads within a method observe earlier writes. */
  unsigned receiver, fields;
  unsigned keys[ZX_PACK_FIELDS], writes[ZX_PACK_FIELDS];
  ZxPackStep steps[ZX_PACK_STEPS];
} ZxPackedLeaf;

typedef struct {
  unsigned kind, id;
} ZxPackValue;

enum { PACK_CONSTANT = 256, PACK_RECEIVER, PACK_STRING };

static inline int zx_pack_numeric(ZxPackValue v) {
  return v.kind == PACK_CONSTANT || v.kind == ZX_NUMBER;
}

/* The caller separately guards the actual wrapper, receiver and numeric fields. */
static inline int zx_analyze_call(const ZxProgram *p, const ZxFunction *f,
                                  unsigned receiver, ZxPackedLeaf *leaf) {
  if (!f->code || f->captures || f->arity <= receiver || f->arity > ZX_PACK_ARGS ||
      f->result != 255 || f->length > 160 || f->registers > ZX_PACK_REGS) {
    return 0;
  }
  for (unsigned i = 0; i < f->arity; ++i) {
    if (f->parameters[i] != 255) {
      return 0;
    }
  }
  ZxPackValue v[ZX_PACK_REGS] = {0}, fields[ZX_PACK_FIELDS];
  *leaf = (ZxPackedLeaf){.arity = f->arity, .receiver = receiver};
  for (unsigned pc = 0; pc < f->length; ++pc) {
    const ZxInstruction *ins = f->code + pc;
    const uint32_t *a = ins->args;
    if (ins->op == ZX_OP_LINE) {
      continue;
    }
    if (!ins->count || a[0] >= f->registers) {
      return 0;
    }
    ZxPackValue out = {0};
    switch (ins->op) {
    case ZX_OP_ARGUMENT:
      if (ins->count != 2 || a[1] >= f->arity) {
        return 0;
      }
      out = (ZxPackValue){receiver && !a[1] ? PACK_RECEIVER : ZX_NUMBER, a[1]};
      break;
    case ZX_OP_MOVE:
      if (ins->count != 2 || a[1] >= f->registers) {
        return 0;
      }
      out = v[a[1]];
      break;
    case ZX_OP_UNDEFINED:
      break;
    case ZX_OP_STRING:
      if (ins->count != 2 || a[1] >= p->string_count) {
        return 0;
      }
      out = (ZxPackValue){PACK_STRING, a[1]};
      break;
    case ZX_OP_NUMBER:
      if (ins->count != 3 || leaf->count == ZX_PACK_STEPS) {
        return 0;
      }
      out = (ZxPackValue){PACK_CONSTANT, ZX_PACK_INPUTS + leaf->count};
      leaf->steps[leaf->count++] =
          (ZxPackStep){a[1] | (uint64_t)a[2] << 32, ZX_PACK_CONST, 0, 0};
      break;
    case ZX_OP_GET: {
      if (ins->count != 3 || a[1] >= f->registers || a[2] >= f->registers ||
          v[a[1]].kind != PACK_RECEIVER || v[a[2]].kind != PACK_STRING) {
        return 0;
      }
      unsigned i = 0, key = v[a[2]].id;
      while (i < leaf->fields && leaf->keys[i] != key) {
        ++i;
      }
      if (i == leaf->fields) {
        if (i == ZX_PACK_FIELDS) {
          return 0;
        }
        leaf->keys[leaf->fields++] = key;
        fields[i] = (ZxPackValue){ZX_NUMBER, ZX_PACK_ARGS + i};
      }
      out = fields[i];
      break;
    }
    case ZX_OP_SET: {
      /* For receiver-field stores the key is
         a literal string on the receiver and the value stays numeric. A
         later read of the same field aliases the written value. */
      if (ins->count != 4 || a[1] >= f->registers || a[2] >= f->registers ||
          v[a[0]].kind != PACK_RECEIVER || v[a[1]].kind != PACK_STRING ||
          !zx_pack_numeric(v[a[2]])) {
        return 0;
      }
      unsigned i = 0, key = v[a[1]].id;
      while (i < leaf->fields && leaf->keys[i] != key) {
        ++i;
      }
      if (i == leaf->fields) {
        if (i == ZX_PACK_FIELDS) {
          return 0;
        }
        leaf->keys[leaf->fields++] = key;
      }
      fields[i] = v[a[2]];
      leaf->writes[i] = v[a[2]].id + 1;
      continue;
    }
    case ZX_OP_BINARY: {
      if (ins->count != 4 || a[1] > ZX_GUARD_GE || a[1] == 5 || a[2] >= f->registers ||
          a[3] >= f->registers || !zx_pack_numeric(v[a[2]]) ||
          !zx_pack_numeric(v[a[3]]) || leaf->count == ZX_PACK_STEPS) {
        return 0;
      }
      unsigned op = a[1] < 4    ? ZX_TRACE_PLAIN + a[1]
                    : a[1] == 4 ? ZX_TRACE_REMAINDER
                                : a[1];
      out = (ZxPackValue){zx_guard_comparison(op) ? ZX_BOOLEAN : ZX_NUMBER,
                          ZX_PACK_INPUTS + leaf->count};
      leaf->steps[leaf->count++] = (ZxPackStep){0, op, v[a[2]].id, v[a[3]].id};
      break;
    }
    case ZX_OP_RETURN:
      if (ins->count != 1 || pc + 1 != f->length ||
          (!zx_pack_numeric(v[a[0]]) && v[a[0]].kind != ZX_BOOLEAN)) {
        return 0;
      }
      leaf->result = v[a[0]].id;
      leaf->type = v[a[0]].kind == ZX_BOOLEAN ? ZX_BOOLEAN : ZX_NUMBER;
      return 1;
    default:
      return 0;
    }
    v[a[0]] = out;
  }
  return 0;
}

#endif
