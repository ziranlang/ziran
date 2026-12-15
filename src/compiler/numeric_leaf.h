#ifndef ZIRAN_COMPILER_NUMERIC_LEAF_H
#define ZIRAN_COMPILER_NUMERIC_LEAF_H

#include "../zx/lua_ops.h"
#include "byte_reader.h"

/* A scalar path has one guard, before its first instruction. Every reachable
   edge must prove the types used at its destination, including backedges.
   There are no calls, allocations or externally visible stores here.
   Keep the ordinary generated body for every other argument shape. */
enum {
  LEAF_SLOTS = 64,
  LEAF_OPS = 256,
  /* Compile-time facts only. Functions and strings cannot escape the region. */
  LEAF_TYPEOF = 240,
  LEAF_TO_NUMBER,
  LEAF_NUMBER_NAME,
  LEAF_BIGINT_NAME,
  LEAF_FALSE,
  LEAF_TRUE,
  LEAF_MIXED = 255
};

static int leaf_name(const ZxProgram *p, unsigned id) {
  static const uint16_t number[] = {'n', 'u', 'm', 'b', 'e', 'r'};
  static const uint16_t bigint[] = {'b', 'i', 'g', 'i', 'n', 't'};
  if (id >= p->string_count || p->strings[id].heap->length != 6) {
    return 0;
  }
  const uint16_t *s = p->strings[id].heap->text;
  return !memcmp(s, number, sizeof number)   ? LEAF_NUMBER_NAME
         : !memcmp(s, bigint, sizeof bigint) ? LEAF_BIGINT_NAME
                                             : 0;
}

static int leaf_boolean(unsigned type) {
  return type == ZX_BOOLEAN || type == LEAF_TRUE || type == LEAF_FALSE;
}

typedef struct {
  unsigned char type[LEAF_SLOTS];
  int reached;
} LeafFacts;

static int leaf_join(LeafFacts *dst, const LeafFacts *src, unsigned count) {
  if (!dst->reached) {
    *dst = *src;
    return 1;
  }
  int changed = 0;
  for (unsigned i = 0; i < count; ++i) {
    if (dst->type[i] != src->type[i] && dst->type[i] != LEAF_MIXED) {
      dst->type[i] = LEAF_MIXED;
      changed = 1;
    }
  }
  return changed;
}

static int leaf_operator(const ZxInstruction *op) {
  uint32_t k = op->args[1];
  if (op->op == ZX_OP_LUA_COMPARE) {
    return k <= ZX_LUA_GE ? (int)k + 6 : -1;
  }
  if (op->op == ZX_OP_BINARY && (k == 4 || (k >= 6 && k <= 17))) {
    return (int)k;
  }
  return k <= 3 ? (int)k : -1;
}

static double leaf_number(const uint32_t *a) {
  return zx_number_bits((uint64_t)a[1] | ((uint64_t)a[2] << 32)).number;
}

typedef struct {
  uint64_t arguments, captures, reads;
  unsigned char exits[LEAF_OPS];
  int has_exit;
} LeafGuards;

static int leaf_analyze(const ZxProgram *p, const ZxFunction *f, LeafFacts *in,
                        LeafGuards *guards) {
  unsigned regs = f->registers, slots = regs + f->locals;
  if (f->arity > f->locals || f->result == ZX_RESULT_ASYNC) {
    return 0;
  }
  in[0].reached = 1;
  for (unsigned i = 0; i < f->arity; ++i) {
    if (f->parameters[i] != ZX_NUMBER && f->parameters[i] != 255) {
      return 0;
    }
    if (f->parameters[i] == ZX_NUMBER) {
      guards->arguments |= UINT64_C(1) << i;
    }
    in[0].type[regs + i] = ZX_NUMBER;
  }
  int changed, useful = 0, returns = 0, loop = 0;
  do {
    changed = 0;
    for (unsigned pc = 0; pc < f->length; ++pc) {
      if (!in[pc].reached) {
        continue;
      }
      LeafFacts out = in[pc];
      const ZxInstruction *op = f->code + pc;
      const uint32_t *a = op->args;
      if (!op->count) {
        goto exit_path;
      }
      unsigned dest = a[0], next = pc + 1;
      unsigned char type;
      switch (op->op) {
      case ZX_OP_LINE:
      case ZX_OP_LUA_DEBUG_INFO:
      case ZX_OP_LUA_DEBUG_SCOPE:
        break;
      case ZX_OP_CLEAR:
        if (a[0] > regs || a[1] > regs - a[0]) {
          return 0;
        }
        memset(out.type + a[0], ZX_VOID, a[1]);
        break;
      case ZX_OP_JUMP:
        if (a[0] >= f->length) {
          return 0;
        }
        loop |= a[0] <= pc;
        changed |= leaf_join(&in[a[0]], &out, slots);
        continue;
      case ZX_OP_BRANCH:
        if (a[0] >= regs || !leaf_boolean(out.type[a[0]]) || a[1] >= f->length) {
          return 0;
        }
        guards->reads |= UINT64_C(1) << a[0];
        if (out.type[a[0]] != LEAF_TRUE) {
          loop |= a[1] <= pc;
          changed |= leaf_join(&in[a[1]], &out, slots);
        }
        if (out.type[a[0]] == LEAF_FALSE) {
          continue;
        }
        break;
      case ZX_OP_RETURN:
        if (a[0] >= regs ||
            (out.type[a[0]] >= LEAF_TYPEOF && !leaf_boolean(out.type[a[0]]))) {
          return 0;
        }
        guards->reads |= UINT64_C(1) << a[0];
        returns = 1;
        continue;
      case ZX_OP_LOCAL_SET:
      case ZX_OP_LOCAL_NEW:
        if (a[0] >= f->locals || a[1] >= regs) {
          return 0;
        }
        guards->reads |= UINT64_C(1) << a[1];
        out.type[regs + a[0]] = out.type[a[1]];
        break;
      default:
        if (dest >= regs) {
          goto exit_path;
        }
        switch (op->op) {
        case ZX_OP_BUILTIN:
          if (a[1] != 19 && a[1] != ZX_BUILTIN_NUMBER) {
            goto exit_path;
          }
          type = a[1] == 19 ? LEAF_TYPEOF : LEAF_TO_NUMBER;
          break;
        case ZX_OP_STRING:
          type = leaf_name(p, a[1]);
          if (!type) {
            goto exit_path;
          }
          break;
        case ZX_OP_CALL:
          if (op->count != 3 || a[1] >= regs || a[2] >= regs ||
              (out.type[a[1]] != LEAF_TYPEOF && out.type[a[1]] != LEAF_TO_NUMBER) ||
              out.type[a[2]] != ZX_NUMBER) {
            goto exit_path;
          }
          guards->reads |= (UINT64_C(1) << a[1]) | (UINT64_C(1) << a[2]);
          type = out.type[a[1]] == LEAF_TYPEOF ? LEAF_NUMBER_NAME : ZX_NUMBER;
          break;
        case ZX_OP_UNDEFINED:
          type = ZX_VOID;
          break;
        case ZX_OP_NUMBER:
          if (!isfinite(leaf_number(a))) {
            return 0;
          }
          type = ZX_NUMBER;
          break;
        case ZX_OP_BOOLEAN:
          type = ZX_BOOLEAN;
          break;
        case ZX_OP_CAPTURE_GET:
          if (a[1] >= LEAF_SLOTS || a[1] >= f->captures) {
            return 0;
          }
          guards->captures |= UINT64_C(1) << a[1];
          type = ZX_NUMBER;
          break;
        case ZX_OP_ARGUMENT:
          if (a[1] >= LEAF_SLOTS) {
            return 0;
          }
          type = ZX_NUMBER;
          break;
        case ZX_OP_MOVE:
          if (a[1] >= regs) {
            return 0;
          }
          guards->reads |= UINT64_C(1) << a[1];
          type = out.type[a[1]];
          break;
        case ZX_OP_LOCAL_GET:
          if (a[1] >= f->locals) {
            return 0;
          }
          guards->reads |= UINT64_C(1) << (regs + a[1]);
          type = out.type[regs + a[1]];
          break;
        case ZX_OP_BINARY:
        case ZX_OP_LUA_ARITH:
        case ZX_OP_LUA_COMPARE: {
          int k = leaf_operator(op);
          if (k < 0 || a[2] >= regs || a[3] >= regs) {
            return 0;
          }
          guards->reads |= (UINT64_C(1) << a[2]) | (UINT64_C(1) << a[3]);
          unsigned left = out.type[a[2]], right = out.type[a[3]];
          if (op->op == ZX_OP_BINARY && (k == 6 || k == 7) &&
              (left == LEAF_NUMBER_NAME || left == LEAF_BIGINT_NAME) &&
              (right == LEAF_NUMBER_NAME || right == LEAF_BIGINT_NAME)) {
            type = ((left == right) == (k == 6)) ? LEAF_TRUE : LEAF_FALSE;
            break;
          }
          if ((k == 6 || k == 7) && leaf_boolean(left) && leaf_boolean(right)) {
            type = ZX_BOOLEAN;
            useful = 1;
            break;
          }
          if (left != ZX_NUMBER || right != ZX_NUMBER) {
            return 0;
          }
          type = k >= 6 && k <= 11 ? ZX_BOOLEAN : ZX_NUMBER;
          useful = 1;
          break;
        }
        case ZX_OP_UNARY:
        case ZX_OP_LUA_UNARY:
          if (a[2] >= regs) {
            return 0;
          }
          guards->reads |= UINT64_C(1) << a[2];
          if (a[1] == (op->op == ZX_OP_UNARY ? 1 : ZX_LUA_UNM) &&
              out.type[a[2]] == ZX_NUMBER) {
            type = ZX_NUMBER;
            useful = 1;
            break;
          }
          if (a[1] != (op->op == ZX_OP_UNARY ? 0 : ZX_LUA_NOT) ||
              !leaf_boolean(out.type[a[2]])) {
            goto exit_path;
          }
          type = out.type[a[2]] == LEAF_TRUE    ? LEAF_FALSE
                 : out.type[a[2]] == LEAF_FALSE ? LEAF_TRUE
                                                : ZX_BOOLEAN;
          break;
        default:
        exit_path:
          /* Stop at the first effect. A pure branch may still return without
             reaching it. No state has been committed at this exit. */
          guards->exits[pc] = 1;
          guards->has_exit = 1;
          continue;
        }
        out.type[dest] = type;
      }
      if (next >= f->length) {
        return 0;
      }
      changed |= leaf_join(&in[next], &out, slots);
    }
  } while (changed);
  if (!useful || !returns || (loop && guards->has_exit)) {
    return 0;
  }
  /* A method may receive a receiver that its numeric body never reads.
     Keep mandatory signature checks. For dynamic parameters require Number
     only if the argument local or one of its projection slots is read on
     the scalar path. Register reuse can conservatively retain a guard. */
  for (unsigned i = 0; i < f->arity; ++i) {
    if ((guards->reads >> (regs + i)) & 1) {
      guards->arguments |= UINT64_C(1) << i;
    }
  }
  for (unsigned pc = 0; pc < f->length; ++pc) {
    const ZxInstruction *op = f->code + pc;
    if (in[pc].reached && !guards->exits[pc] && op->op == ZX_OP_ARGUMENT &&
        ((guards->reads >> op->args[0]) & 1)) {
      guards->arguments |= UINT64_C(1) << op->args[1];
    }
  }
  return 1;
}

static void emit_numeric_leaf(FILE *out, const ZxProgram *p, const ZxFunction *f,
                              const unsigned char *labels) {
  unsigned regs = f->registers;
  if (!regs || regs > LEAF_SLOTS || f->locals > LEAF_SLOTS - regs || !f->length ||
      f->length > LEAF_OPS) {
    return;
  }
  LeafFacts in[LEAF_OPS] = {0};
  LeafGuards guards = {0};
  /* A numeric prefix can return on a bounds error even when the main path
     reads a string. Give the reader that whole path before specializing. */
  if (emit_byte_reader(out, p, f) || !leaf_analyze(p, f, in, &guards)) {
    return;
  }
  /* Decline if a frame, callback or collection might be observable. Neither
     heap limit can change during this allocation-free path. */
  fputs("  if (r->depth < 512 && !r->lua_debug_event &&\n"
        "      r->heap_count <= r->next_collection &&\n"
        "      (!r->next_collection_bytes || r->allocation_bytes < "
        "r->next_collection_bytes)",
        out);
  if (f->arity) {
    fprintf(out, " &&\n      argc >= %u", f->arity);
  }
  for (unsigned i = 0; i < LEAF_SLOTS; ++i) {
    if ((guards.arguments >> i) & 1) {
      fprintf(out, " &&\n      argc > %u && args[%u].type == ZX_NUMBER", i, i);
    }
    if ((guards.captures >> i) & 1) {
      fprintf(
          out,
          " &&\n      closure.heap->length > %u && closure.heap->items[%u].type == "
          "ZX_CELL &&\n      closure.heap->items[%u].heap->items[0].type == ZX_NUMBER",
          i, i, i);
    }
  }
  fprintf(out, ") {\n    double n[%u] = {0};\n", regs + f->locals);
  for (unsigned i = 0; i < f->arity; ++i) {
    if ((guards.arguments >> i) & 1) {
      fprintf(out, "    n[%u] = args[%u].number;\n", regs + i, i);
    }
  }
  for (unsigned pc = 0; pc < f->length; ++pc) {
    if (!in[pc].reached) {
      continue;
    }
    const ZxInstruction *op = f->code + pc;
    const uint32_t *a = op->args;
    if (labels[pc]) {
      fprintf(out, "N%u:\n", pc);
    }
    if (guards.exits[pc]) {
      fputs("    goto numeric_slow;\n", out);
      continue;
    }
    switch (op->op) {
    case ZX_OP_LINE:
    case ZX_OP_LUA_DEBUG_INFO:
    case ZX_OP_LUA_DEBUG_SCOPE:
      fputs("    ;\n", out);
      break;
    case ZX_OP_CLEAR:
      fprintf(out, "    memset(n + %u, 0, %u * sizeof *n);\n", a[0], a[1]);
      break;
    case ZX_OP_CAPTURE_GET:
      fprintf(out, "    n[%u] = closure.heap->items[%u].heap->items[0].number;\n", a[0],
              a[1]);
      break;
    case ZX_OP_JUMP:
      fprintf(out, "    goto N%u;\n", a[0]);
      break;
    case ZX_OP_BRANCH:
      if (in[pc].type[a[0]] == LEAF_FALSE) {
        fprintf(out, "    goto N%u;\n", a[1]);
      } else if (in[pc].type[a[0]] == LEAF_TRUE) {
        fputs("    ;\n", out);
      } else {
        fprintf(out, "    if (!n[%u]) goto N%u;\n", a[0], a[1]);
      }
      break;
    case ZX_OP_RETURN:
      fprintf(out, "    return (ZxValue){%u, .number = n[%u]};\n",
              leaf_boolean(in[pc].type[a[0]]) ? ZX_BOOLEAN : in[pc].type[a[0]], a[0]);
      break;
    case ZX_OP_LOCAL_SET:
    case ZX_OP_LOCAL_NEW:
      fprintf(out, "    n[%u] = n[%u];\n", regs + a[0], a[1]);
      break;
    case ZX_OP_LOCAL_GET:
      fprintf(out, "    n[%u] = n[%u];\n", a[0], regs + a[1]);
      break;
    case ZX_OP_MOVE:
      fprintf(out, "    n[%u] = n[%u];\n", a[0], a[1]);
      break;
    case ZX_OP_UNDEFINED:
      fprintf(out, "    n[%u] = 0;\n", a[0]);
      break;
    case ZX_OP_NUMBER:
      fprintf(out, "    n[%u] = %a;\n", a[0], leaf_number(a));
      break;
    case ZX_OP_BOOLEAN:
      fprintf(out, "    n[%u] = %u;\n", a[0], !!a[1]);
      break;
    case ZX_OP_ARGUMENT:
      if ((guards.arguments >> a[1]) & 1) {
        fprintf(out, "    n[%u] = args[%u].number;\n", a[0], a[1]);
      } else {
        fputs("    ;\n", out);
      }
      break;
    case ZX_OP_BUILTIN:
      fputs("    ;\n", out);
      break;
    case ZX_OP_STRING:
      fprintf(out, "    n[%u] = %d;\n", a[0], leaf_name(p, a[1]));
      break;
    case ZX_OP_CALL:
      if (in[pc].type[a[1]] == LEAF_TYPEOF) {
        fprintf(out, "    n[%u] = %d;\n", a[0], LEAF_NUMBER_NAME);
      } else {
        fprintf(out, "    n[%u] = n[%u];\n", a[0], a[2]);
      }
      break;
    case ZX_OP_UNARY:
    case ZX_OP_LUA_UNARY:
      fprintf(out, "    n[%u] = %cn[%u];\n", a[0],
              in[pc].type[a[2]] == ZX_NUMBER ? '-' : '!', a[2]);
      break;
    default: {
      int k = leaf_operator(op);
      if (k == 4) {
        fprintf(out, "    n[%u] = fmod(n[%u], n[%u]);\n", a[0], a[2], a[3]);
        break;
      }
      if (k >= 12) {
        fprintf(out, "    n[%u] = zx_bitwise_number(%d, n[%u], n[%u]);\n", a[0], k,
                a[2], a[3]);
        break;
      }
      static const char *const operators[] = {"+",  "-",  "*", "/",  NULL, NULL,
                                              "==", "!=", "<", "<=", ">",  ">="};
      fprintf(out, "    n[%u] = n[%u] %s n[%u];\n", a[0], a[2], operators[k], a[3]);
    }
    }
  }
  fputs("  }\n", out);
  if (guards.has_exit) {
    fputs("numeric_slow: ;\n", out);
  }
}
#endif
