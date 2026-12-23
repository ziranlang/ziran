#ifndef ZIRAN_TESTS_LIVE_CHANGES_H
#define ZIRAN_TESTS_LIVE_CHANGES_H
/* Changes instructions that the reader has already checked, in ways it would accept
   too: another register, constant, text, local or operator, or a later target. The
   result means nothing, but it must mean the same in every way to run it. */
#include "zx/heap.h"
#include "zx/opcodes.h"
#include <stdlib.h>
#include <string.h>

static uint32_t change_state;

static uint32_t change_dice(uint32_t sides) {
  change_state ^= change_state << 13;
  change_state ^= change_state >> 17;
  change_state ^= change_state << 5;
  return change_state % sides;
}

/* Marks the registers and locals that hold cells, which are no values. Refuses a
   function with values of a fixed type, whose instructions rely on them. */
static int change_allowed(const ZxFunction *f, unsigned char *cells) {
  if (f->types || !f->code || !f->registers || f->length < 4 || f->length > 4000) {
    return 0;
  }
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *i = f->code + pc;
    if (i->op >= ZX_OP_DIRECT && i->op != ZX_OP_ARITH && i->op != ZX_OP_UNARY) {
      return 0;
    }
    if (i->op == ZX_OP_CELL_LOCAL) {
      cells[i->args[0]] = cells[f->registers + i->args[1]] = 1;
    } else if (i->op == ZX_OP_CELL_CAPTURE) {
      cells[i->args[0]] = 1;
    }
  }
  return 1;
}

static void change_register(const ZxFunction *f, const unsigned char *cells,
                            uint32_t *operand) {
  uint32_t reg = change_dice(f->registers);
  if (!cells[*operand] && !cells[reg]) {
    *operand = reg;
  }
}

static void change_instruction(const ZxRuntime *r, const ZxFunction *f,
                               const unsigned char *cells, uint32_t pc) {
  static const double whole[] = {0, 1, 2, 7, 31, 32, 255, 65536, 2147483647};
  static const double any[] = {0, -1, 0.5, -7.5, 4294967296, 1e300, 1e-300};
  ZxInstruction *i = f->code + pc;
  uint32_t *a = i->args;
  switch (i->op) {
  case ZX_OP_NUMBER: {
    /* Where an instruction needs an integer, the reader has made sure of it. */
    double number;
    memcpy(&number, a + 1, sizeof number);
    number = number >= 0 && number < 4294967296.0 && number == (uint32_t)number
                 ? whole[change_dice(sizeof whole / sizeof *whole)]
                 : any[change_dice(sizeof any / sizeof *any)];
    memcpy(a + 1, &number, sizeof number);
    return;
  }
  case ZX_OP_BOOLEAN:
    a[1] ^= 1;
    return;
  case ZX_OP_STRING:
    a[1] = change_dice(r->program.string_count);
    return;
  case ZX_OP_JUMP:
  case ZX_OP_BRANCH:
    if (i->op == ZX_OP_BRANCH && change_dice(2)) {
      change_register(f, cells, a);
    } else if (pc + 2 < f->length) {
      a[i->op == ZX_OP_BRANCH] = pc + 1 + change_dice(f->length - pc - 1);
    }
    return;
  case ZX_OP_ARITH:
    if (change_dice(2)) {
      a[1] = change_dice(18);
    } else {
      change_register(f, cells, a + 2 + change_dice(2));
    }
    return;
  case ZX_OP_LOCAL_GET:
  case ZX_OP_LOCAL_SET:
  case ZX_OP_LOCAL_NEW: {
    uint32_t *local = a + (i->op == ZX_OP_LOCAL_GET), to = change_dice(f->locals);
    if (!cells[f->registers + *local] && !cells[f->registers + to]) {
      *local = to;
    }
    return;
  }
  case ZX_OP_MOVE:
  case ZX_OP_GET:
  case ZX_OP_SET:
  case ZX_OP_CALL:
  case ZX_OP_ARRAY:
    change_register(f, cells, a + change_dice(i->count));
    return;
  case ZX_OP_RETURN:
  case ZX_OP_THROW:
    /* Callers rely on a declared type of the result, marked by any other number. */
    if (i->op == ZX_OP_THROW || f->result == 255) {
      change_register(f, cells, a);
    }
    return;
  default:
    return;
  }
}

static void change_program(ZxRuntime *r, uint32_t seed) {
  change_state = seed * 2654435761u | 1;
  uint32_t count = r->program.function_count;
  for (uint32_t left = 1 + count / 12; left--;) {
    uint32_t id = change_dice(count);
    const ZxFunction *f = r->program.functions + id;
    zx_ready_function(r, id);
    unsigned char *cells = calloc((size_t)f->registers + f->locals + 1, 1);
    if (cells && change_allowed(f, cells)) {
      change_instruction(r, f, cells, change_dice(f->length));
    }
    free(cells);
  }
}

#endif
