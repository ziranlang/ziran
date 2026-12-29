/* Module-entry closure bindings must be straight-line and dominating.
 * Every owner-slot write in init has to be an adjacent CLOSURE/GLOBAL_SET
 * pair on the only path through init, including the pair whose store is the
 * last instruction before RETURN. Branch, jump, throw, try, await, guarded,
 * early returns, duplicates, aliases and non-pair slot writes reject the
 * whole map, so a direct call can never reach a function the slot value
 * does not name. The integration test also exercises actual encoded calls.
 */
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
  uint32_t **bindings, **entries;
} Linkage;

typedef struct {
  uint32_t *uses, *named, *flow, *spill, *local_numbers, *cell, *numbers, *packs,
      *blocks;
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

static uint32_t direct_call(Lower *l, uint32_t fn, const ZxInstruction *op) {
  (void)l;
  (void)fn;
  (void)op;
  return 0;
}

static uint32_t typed_result(const ZxFunction *f) {
  (void)f;
  return 0;
}

static void write_typed(Lower *l, uint32_t r, uint32_t v, uint32_t t) {
  (void)l;
  (void)r;
  (void)v;
  (void)t;
}

static void write_value(Lower *l, uint32_t r, uint32_t v) {
  (void)l;
  (void)r;
  (void)v;
}

#define EMIT(...)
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
  /* Control transfer covers every non-fall-through opcode, nothing else. */
  static const unsigned control[] = {ZX_OP_JUMP,   ZX_OP_BRANCH, ZX_OP_RETURN,
                                     ZX_OP_THROW,  ZX_OP_TRY,    ZX_OP_AWAIT,
                                     ZX_OP_GUARDED};
  for (size_t i = 0; i < sizeof control / sizeof *control; i++) {
    assert(control_transfer(control[i]));
  }
  static const unsigned plain[] = {ZX_OP_UNDEFINED,  ZX_OP_NUMBER,     ZX_OP_MOVE,
                                   ZX_OP_GLOBAL_GET, ZX_OP_GLOBAL_SET, ZX_OP_CALL,
                                   ZX_OP_CLOSURE,    ZX_OP_LINE,       ZX_OP_CLEAR};
  for (size_t i = 0; i < sizeof plain / sizeof *plain; i++) {
    assert(!control_transfer(plain[i]));
  }

  { /* Straight-line pairs, the store of the last pair immediately before
       RETURN: both slots bind and dominate the return. */
    ZxInstruction init[] = {
        INST(ZX_OP_CLOSURE, 1, 1), INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_CLOSURE, 2, 2), INST(ZX_OP_GLOBAL_SET, 0, 1, 2),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 5);
    uint32_t *map = bound_entries(program, 0);
    assert(map && map[0] == 2 && map[1] == 3);
    free(map);
  }
  { /* Other statements may surround the pairs. */
    ZxInstruction init[] = {
        INST(ZX_OP_NUMBER, 0, 1, 0),
        INST(ZX_OP_CLOSURE, 1, 1),
        INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 4);
    uint32_t *map = bound_entries(program, 0);
    assert(map && map[0] == 2 && map[1] == 0);
    free(map);
  }
  { /* A pair behind a branch may never execute: rejected. */
    ZxInstruction init[] = {
        INST(ZX_OP_NUMBER, 0, 1, 0), INST(ZX_OP_BRANCH, 0, 4),
        INST(ZX_OP_CLOSURE, 1, 1),   INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 5);
    assert(!bound_entries(program, 0));
  }
  { /* A jump anywhere rejects; the pair could sit in a loop body. */
    ZxInstruction init[] = {
        INST(ZX_OP_NUMBER, 0, 1, 0), INST(ZX_OP_JUMP, 3),
        INST(ZX_OP_CLOSURE, 1, 1),   INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 5);
    assert(!bound_entries(program, 0));
  }
  { /* An early return makes later pairs dead code: rejected. */
    ZxInstruction init[] = {
        INST(ZX_OP_RETURN, 0),
        INST(ZX_OP_CLOSURE, 1, 1),
        INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 4);
    assert(!bound_entries(program, 0));
  }
  { /* Throw, try, await and guarded suspend or escape: rejected. */
    const unsigned escapes[] = {ZX_OP_THROW, ZX_OP_TRY, ZX_OP_AWAIT, ZX_OP_GUARDED};
    for (size_t k = 0; k < sizeof escapes / sizeof *escapes; k++) {
      ZxInstruction init[] = {
          INST(ZX_OP_CLOSURE, 1, 1),
          INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
          {escapes[k], 4, (uint32_t[]){0, 0, 0, 0}},
          INST(ZX_OP_RETURN, 0),
      };
      ZxProgram *program = program_with(init, 4);
      assert(!bound_entries(program, 0));
    }
  }
  { /* Rebinding one slot twice is rejected. */
    ZxInstruction init[] = {
        INST(ZX_OP_CLOSURE, 1, 1), INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_CLOSURE, 2, 2), INST(ZX_OP_GLOBAL_SET, 0, 0, 2),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 5);
    assert(!bound_entries(program, 0));
  }
  { /* The consumed pair must not hide a final, adjacent reassignment. */
    ZxInstruction init[] = {
        INST(ZX_OP_NUMBER, 0, 0, 0),     INST(ZX_OP_CLOSURE, 1, 1),
        INST(ZX_OP_GLOBAL_SET, 0, 0, 1), INST(ZX_OP_GLOBAL_SET, 0, 0, 0),
        INST(ZX_OP_RETURN, 0),
    };
    assert(!bound_entries(program_with(init, 5), 0));
    init[3] = INST(ZX_OP_GLOBAL_SET, 0, 1, 1);
    assert(!bound_entries(program_with(init, 5), 0));
  }
  { /* An earlier initializer can read the slot before it has a value. */
    ZxModule modules[] = {{.init = 0, .slots = 1}, {.init = 1, .slots = 2}};
    ZxFunction functions[] = {{.module = 0}, {.module = 1}};
    ZxProgram p = {.module_count = 2,
                   .modules = modules,
                   .function_count = 2,
                   .functions = functions};
    uint32_t first[] = {1}, second[] = {1, 2};
    uint32_t *entries[] = {first, second};
    Linkage link = {.program = &p, .entries = entries};
    ZxInstruction read = INST(ZX_OP_GLOBAL_GET, 0, 1, 0);
    check_binding(&link, 0, &read);
    assert(!second[0] && second[1] == 2);
    read = INST(ZX_OP_GLOBAL_GET, 0, 0, 0);
    check_binding(&link, 1, &read);
    assert(first[0] == 1);
  }
  { /* Aliasing through a slot read is rejected. */
    ZxInstruction init[] = {
        INST(ZX_OP_CLOSURE, 1, 1),       INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_GLOBAL_GET, 2, 0, 0), INST(ZX_OP_GLOBAL_SET, 0, 1, 2),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 5);
    assert(!bound_entries(program, 0));
  }
  { /* A declared binding starts as undefined: rejected. */
    ZxInstruction init[] = {
        INST(ZX_OP_UNDEFINED, 0),  INST(ZX_OP_GLOBAL_SET, 0, 0, 0),
        INST(ZX_OP_CLOSURE, 1, 1), INST(ZX_OP_GLOBAL_SET, 0, 1, 1),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 5);
    assert(!bound_entries(program, 0));
  }
  { /* Private bindings stay stricter than bound entries: a module with a
       leading statement keeps its entry map but has no private map. */
    ZxInstruction init[] = {
        INST(ZX_OP_NUMBER, 0, 1, 0),
        INST(ZX_OP_CLOSURE, 1, 1),
        INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 4);
    uint32_t *map = private_bindings(program, 0);
    assert(!map);
    map = bound_entries(program, 0);
    assert(map && map[0] == 2);
    free(map);
  }
  { /* A slot write outside init invalidates the recorded entry. */
    ZxInstruction init[] = {
        INST(ZX_OP_CLOSURE, 1, 1),
        INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
        INST(ZX_OP_RETURN, 0),
    };
    ZxProgram *program = program_with(init, 3);
    static uint32_t *no_bindings[1], *entries[1];
    Linkage link = {.program = program, .bindings = no_bindings, .entries = entries};
    no_bindings[0] = NULL;
    entries[0] = bound_entries(program, 0);
    assert(entries[0] && entries[0][0] == 2);
    ZxInstruction rewrite = INST(ZX_OP_GLOBAL_SET, 0, 0, 1);
    check_binding(&link, 1, &rewrite);
    assert(entries[0][0] == 0);
    free(entries[0]);
  }
  printf("PASS bound entries: straight-line dominating pairs bind, conditional, "
         "dead, escaping, duplicate, alias and declared writes reject\n");
  return 0;
}
