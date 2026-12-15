#ifndef ZIRAN_ZX_OPCODES_H
#define ZIRAN_ZX_OPCODES_H
#include "guard_ids.h"

enum {

#define ZX_INSTRUCTION(name, number, count, ...) ZX_OP_##name = number,
#include "instructions.def"
#undef ZX_INSTRUCTION
};
static const int zx_operand_counts[] = {
    0,
#define ZX_INSTRUCTION(name, number, count, ...) [number] = count,
#include "instructions.def"
#undef ZX_INSTRUCTION
};
#endif
