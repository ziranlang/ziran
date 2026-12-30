/* Exercise the compiler's private closure proof and leaf expansion limits. */
#include "zx/runtime.h"
#include "zx/image.h"
#include "zx/opcodes.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void zx_error(const char *message, ...) {
  (void)message;
  abort();
}

/* Minimal mirrors of the codegen context the shared header expects. */
typedef struct {
  const ZxProgram *program;
  uint32_t **bindings;
} Linkage;

typedef struct {
  uint32_t *uses, *named, *flow, *spill, *local_numbers, *cell, *numbers, *packs,
      *blocks, *typed, *value;
  uint32_t init, pack, registers;
  const ZxFunction *fn;
  Linkage *link;
} Lower;

static uint32_t *slots(uint32_t n) {
  uint32_t *map = calloc(n ? n : 1, sizeof *map);
  if (!map) {
    abort();
  }
  return map;
}

static uint32_t parameter(const ZxFunction *f, uint32_t k) {
  (void)f;
  (void)k;
  return 0;
}

static uint32_t numeric_binary(Lower *l, uint32_t op, uint32_t x, uint32_t y) {
  (void)l;
  (void)op;
  (void)x;
  (void)y;
  return 0;
}

#define typed_result(f) ZX01_DYN
#define comparison_predicate(op) (op)
#define number_compare(l, op, x, y) numeric_binary(l, op, x, y)
#define EMIT(op, type, ...) ((void)(uint32_t[]){__VA_ARGS__}, 0u)
#define CONST 0
#define F64 1
#define NEG 2
#define NONE UINT32_MAX

#include "compiler/codegen/inline_number.h"

#define INST(opcode, ...)                                                              \
  (ZxInstruction) {                                                                    \
    .op = (opcode), .count = sizeof((uint32_t[]){__VA_ARGS__}) / 4,                    \
    .args = (uint32_t[]) {                                                             \
      __VA_ARGS__                                                                      \
    }                                                                                  \
  }

static ZxFunction make_fn(uint32_t module, uint32_t length, ZxInstruction *code) {
  return (ZxFunction){.name = 0,
                      .module = module,
                      .arity = 0,
                      .captures = 0,
                      .locals = 0,
                      .registers = 8,
                      .length = length,
                      .code = code};
}

/* One module with two slots, its init at function 0 and two candidate
 * closures at functions 1 and 2. */
static ZxProgram make_program(ZxFunction *functions, uint32_t count) {
  static ZxModule module;
  module = (ZxModule){.id = 0, .init = 0, .slots = 2};
  return (ZxProgram){.string_count = 0,
                     .module_count = 1,
                     .function_count = count,
                     .root = 0,
                     .resource_count = 0,
                     .resources = NULL,
                     .entry = 0,
                     .view = -1,
                     .strings = NULL,
                     .modules = &module,
                     .functions = functions};
}

static ZxProgram *program_with(ZxInstruction *init, uint32_t length) {
  static uint32_t result[] = {0};
  static ZxInstruction body[] = {{ZX_OP_RETURN, 1, result}};
  static ZxFunction functions[3];
  functions[0] = make_fn(0, length, init);
  functions[1] = make_fn(0, 1, body);
  functions[2] = make_fn(0, 1, body);
  static ZxProgram program;
  program = make_program(functions, 3);
  return &program;
}

int main(void) {
  ZxInstruction init[] = {
      INST(ZX_OP_CLOSURE, 1, 1), INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
      INST(ZX_OP_CLOSURE, 2, 2), INST(ZX_OP_GLOBAL_SET, 0, 1, 2),
      INST(ZX_OP_UNDEFINED, 0),  INST(ZX_OP_RETURN, 0),
  };
  ZxProgram *program = program_with(init, 6);
  uint32_t *map = private_bindings(program, 0);
  assert(map && map[0] == 2 && map[1] == 3);
  Linkage link = {.program = program, .bindings = &map};
  ZxInstruction rewrite = INST(ZX_OP_GLOBAL_SET, 0, 0, 1);
  check_binding(&link, 1, &rewrite);
  assert(!map[0] && map[1] == 3);
  free(map);
  /* Invalid pairs have the same size and valid tail as the accepted case. */
  const unsigned reject[] = {ZX_OP_JUMP,       ZX_OP_BRANCH,     ZX_OP_RETURN,
                             ZX_OP_THROW,      ZX_OP_TRY,        ZX_OP_AWAIT,
                             ZX_OP_GUARDED,    ZX_OP_GLOBAL_GET, ZX_OP_UNDEFINED,
                             ZX_OP_GLOBAL_SET, ZX_OP_NUMBER};
  for (size_t k = 0; k < sizeof reject / sizeof *reject; k++) {
    init[2].op = reject[k];
    assert(!private_bindings(program, 0));
  }
  init[2].op = ZX_OP_CLOSURE;
  init[3].args[1] = 0;
  assert(!private_bindings(program, 0));
  init[3].args[1] = 1;
  init[3].args[2] = 1;
  assert(!private_bindings(program, 0));
  ZxInstruction code[] = {INST(ZX_OP_LOCAL_GET, 0, 0), INST(ZX_OP_LOCAL_GET, 1, 1),
                          INST(ZX_OP_ARITH, 2, 6, 0, 1), INST(ZX_OP_RETURN, 2)};
  ZxFunction leaf = make_fn(0, 4, code);
  leaf.arity = 2;
  uint32_t args[] = {1, 2}, budget = 0;
  int boxed;
  assert(!leaf_body(NULL, &leaf, args, &budget, 1, &boxed));
  budget = 1;
  assert(leaf_body(NULL, &leaf, args, &budget, 1, &boxed) && boxed && budget == 1);
  Lower lower = {0};
  assert(leaf_body(&lower, &leaf, args, &budget, 1, &boxed) && !budget);
  budget = 1;
  code[2].args[1] = 8;
  assert(!leaf_body(NULL, &leaf, args, &budget, 1, &boxed));
  assert(leaf_body(NULL, &leaf, args, &budget, 0, &boxed) && boxed);
  code[2].op = ZX_OP_CALL;
  assert(!leaf_body(NULL, &leaf, args, &budget, 0, &boxed));
  puts("PASS private bindings, comparison types and expansion budget");
  return 0;
}
