#ifndef ZIRAN_ZX_LINK_STRINGS_H
#define ZIRAN_ZX_LINK_STRINGS_H
#include "runtime.h"
#include "opcodes.h"
#include <stdlib.h>
#include <string.h>

/* The binary importer and the final pool compactor must agree on every string
 * operand, including method names. */
static uint32_t zx_link_string_id(uint32_t *map, uint32_t count, uint32_t id,
                                  int relocate) {
  if (id >= count) {
    zx_error("invalid linked string index");
  }
  if (!relocate) {
    map[id] = 1;
    return id;
  }
  return map[id];
}

static inline void zx_link_strings(ZxInstruction op, uint32_t *map, uint32_t count,
                                   int relocate) {
  uint32_t *a = op.args;
#define STRING(i) a[i] = zx_link_string_id(map, count, a[i], relocate)
  switch (op.op) {
  case ZX_OP_STRING:
  case ZX_OP_SERVICE:
  case ZX_OP_VALUE_SERVICE:
  case ZX_OP_NATIVE:
    STRING(1);
    break;
  case ZX_OP_OBJECT:
    for (uint32_t k = 1; k < op.count; k += 2) {
      STRING(k);
    }
    break;
  case ZX_OP_METHOD:
  case ZX_OP_METHOD_SPREAD:
    STRING(2);
    break;
  }
#undef STRING
}

/* Debug records carry string ids beside the code: the function record holds
   [first line, last line, capture names...] and the scope record pairs each
   local name with its cell. Lines are raw numbers, so the names start at
   word two; scope names sit on the even words after the two-word header. */
static void zx_link_debug_strings(ZxFunction *fn, uint32_t *map, uint32_t count,
                                  int relocate) {
  if (fn->debug_info) {
    for (uint32_t k = 2; k < fn->debug_info_count; k++) {
      fn->debug_info[k] = zx_link_string_id(map, count, fn->debug_info[k], relocate);
    }
  }
  if (fn->debug_scope) {
    for (uint32_t k = 2; k + 1 < fn->debug_scope_len; k += 2) {
      fn->debug_scope[k] = zx_link_string_id(map, count, fn->debug_scope[k], relocate);
    }
  }
}

/* Gives kinds NEW instead of OLD in FN where the kind is the first argument of the
 * INSTANCE or PROTOTYPE builtin, a NUMBER that the image uses for nothing else. */
static inline void zx_link_kinds(ZxFunction *fn, const uint32_t *old,
                                 const uint32_t *new, uint32_t count) {
  uint32_t registers = fn->registers ? fn->registers : 1;
  uint32_t *def = malloc(registers * sizeof *def);
  if (!def) {
    zx_error("out of memory");
  }
  memset(def, 0xff, registers * sizeof *def);
  for (uint32_t pc = 0; pc < fn->length; pc++) {
    ZxInstruction *op = &fn->code[pc];
    if (op->op == ZX_OP_CALL && op->count >= 3 && op->args[1] < registers &&
        op->args[2] < registers && def[op->args[1]] != UINT32_MAX &&
        def[op->args[2]] != UINT32_MAX) {
      const ZxInstruction *callee = &fn->code[def[op->args[1]]];
      ZxInstruction *kind = &fn->code[def[op->args[2]]];
      if (callee->op == ZX_OP_BUILTIN && callee->count >= 2 &&
          (callee->args[1] == ZX_BUILTIN_INSTANCE ||
           callee->args[1] == ZX_BUILTIN_PROTOTYPE) &&
          kind->op == ZX_OP_NUMBER && kind->count >= 3) {
        uint64_t bits = (uint64_t)kind->args[2] << 32 | kind->args[1];
        double number;
        memcpy(&number, &bits, sizeof number);
        for (uint32_t i = 0; i < count; i++) {
          if (number == old[i]) {
            number = new[i];
            memcpy(&bits, &number, sizeof bits);
            kind->args[1] = (uint32_t)bits;
            kind->args[2] = (uint32_t)(bits >> 32);
            break;
          }
        }
      }
    }
    if (op->count && op->args[0] < registers) {
      def[op->args[0]] = pc;
    }
  }
  free(def);
}

#endif
