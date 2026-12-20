#include "lua.h"
#include "../emit.h"
#include "../../zx/lua_ops.h"
#include "../../zx/opcodes.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LUA_COMPARE_BASE = 10 };

/* Lua module globals: slot 0 holds the chunk's returned value (the default
   export) and slot 1 the global environment table. */
enum { MODULE_RESULT, MODULE_ENVIRONMENT, MODULE_SLOTS };

/* ZX binary operation numbers used for numeric for loops. */
enum {
  BINARY_ADD = 0,
  BINARY_LESS_EQUAL = 9,
  BINARY_GREATER = 10,
  BINARY_GREATER_EQUAL = 11
};

typedef struct {
  uint32_t *data;
  size_t count, capacity;
  uint32_t small[8];
} Words;

typedef struct Loop Loop;

struct Loop {
  Loop *parent;
  Words breaks;
};

typedef struct Label Label;

struct Label {
  const char *name;
  int block;
  uint32_t at;
  size_t start;
  Label *next;
};

typedef struct {
  int parent;
} Block;

typedef struct Emit Emit;

struct Emit {
  CodeBuffer code;
  Arena *scratch;
  Frontend *frontend;
  SourceModule *module;
  LuaFunction *source;
  uint32_t index, registers, locals, environment, varargs;
  uint32_t peak, cell_end;
  int is_chunk, runtime_chunk;
  Loop *loop;
  Label *labels, *gotos;
  Block *scopes;
  int block, blocks, block_capacity;
  /* Debug metadata: [first, last, capture-name...] words for the function
     itself and the entry scope's [line, position, name, slot-flag...] pairs
     for every declared local, parameters first. */
  Words debug_info, debug_locals;
  /* Source line table: byte offsets just after each newline. */
  const size_t *lines;
  size_t line_count;
  uint32_t line;
};

static void lower_block(Emit *, LuaNode *);
static uint32_t expression(Emit *, LuaNode *);
static uint32_t entry(Emit *, int);

static void *resize(void *p, size_t count, size_t size) {
  p = realloc(p, (count ? count : 1) * size);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static void *scratch_array(Emit *e, const void *data, size_t used, size_t capacity,
                           size_t size) {
  if (capacity < used || capacity > SIZE_MAX / size) {
    zx_error("Lua compiler buffer overflow");
  }
  void *next = source_alloc(e->scratch, capacity * size);
  if (used) {
    memcpy(next, data, used * size);
  }
  return next;
}

static void push(Emit *e, Words *w, uint32_t value) {
  if (!w->capacity) {
    w->data = w->small;
    w->capacity = sizeof w->small / sizeof *w->small;
  } else if (w->count == w->capacity) {
    w->capacity *= 2;
    w->data = scratch_array(e, w->data, w->count, w->capacity, sizeof *w->data);
  }
  w->data[w->count++] = value;
}

static ZxFunction *output(Emit *e) {
  return &e->frontend->runtime->program.functions[e->index];
}

static uint32_t emit_words(Emit *e, uint32_t op, const uint32_t *args, size_t count) {
  return append_instruction(&e->code, output(e), op, args, count, 0, 0);
}

#define EMIT(e, op, ...)                                                               \
  emit_words(e, ZX_OP_##op, (uint32_t[]){__VA_ARGS__},                                 \
             sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t temporary(Emit *e, uint32_t op, const uint32_t *args, size_t count) {
  uint32_t reg = e->registers++;
  append_instruction(&e->code, output(e), op, args, count, 1, reg);
  return reg;
}

#define TEMP(e, op, ...)                                                               \
  temporary(e, ZX_OP_##op, (uint32_t[]){__VA_ARGS__},                                  \
            sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t here(Emit *e) {
  return output(e)->length;
}

static void patch(Emit *e, uint32_t instruction, uint32_t operand, uint32_t target) {
  output(e)->code[instruction].args[operand] = target;
}

static uint32_t jump(Emit *e) {
  return EMIT(e, JUMP, 0);
}

static void move(Emit *e, uint32_t target, uint32_t value) {
  EMIT(e, MOVE, target, value);
}

static uint32_t fresh(Emit *e) {
  return e->registers++;
}

static uint32_t nil(Emit *e) {
  return TEMP(e, UNDEFINED);
}

static uint32_t number(Emit *e, double value) {
  uint64_t bits;
  memcpy(&bits, &value, 8);
  return TEMP(e, NUMBER, (uint32_t)bits, (uint32_t)(bits >> 32));
}

static uint32_t string_index(Emit *e, const char *text, size_t length, int *ascii) {
  uint16_t *units = resize(NULL, length, sizeof *units);
  *ascii = 1;
  for (size_t i = 0; i < length; i++) {
    units[i] = (unsigned char)text[i];
    if (units[i] >= 0x80) {
      *ascii = 0;
    }
  }
  uint32_t index = frontend_units(e->frontend, units, length);
  free(units);
  return index;
}

static uint32_t string(Emit *e, const char *text, size_t length) {
  int ascii;
  uint32_t index = string_index(e, text, length, &ascii);
  uint32_t value = TEMP(e, STRING, index);
  /* Non-ASCII text needs the Lua byte string now; plain text converts when
     a module entry first needs its bytes. */
  return ascii ? value : TEMP(e, CALL, entry(e, LUA_LIB_LITERAL), value);
}

/* The source line of a byte offset, 1-based. */
static uint32_t source_line(Emit *e, size_t offset) {
  size_t low = 0, high = e->line_count;
  while (high - low > 1) {
    size_t middle = (low + high) / 2;
    if (e->lines[middle] <= offset) {
      low = middle;
    } else {
      high = middle;
    }
  }
  return (uint32_t)(low + 1);
}

/* Chunk frames report the line of the statement they run. Emit a LINE
   record when the position changes; the interpreter stores it on the frame
   for error positions and for the debug library. Loop headers emit before
   the backedge target so every iteration refreshes the line. */
static void mark_line(Emit *e, size_t offset) {
  uint32_t line = source_line(e, offset);
  if (line != e->line) {
    e->line = line;
    EMIT(e, LINE, line);
  }
}

static uint32_t name_index(Emit *e, const char *text) {
  int ascii;
  return string_index(e, text, strlen(text), &ascii);
}

static _Noreturn void error_at(Emit *e, size_t start, const char *message,
                               const char *detail) {
  source_error(&e->module->source, start, message, detail);
}

/* Blocks and labels */

static void enter_block(Emit *e) {
  if (e->blocks == e->block_capacity) {
    if (e->block_capacity > INT_MAX / 2) {
      zx_error("too many Lua blocks");
    }
    e->block_capacity = e->block_capacity ? e->block_capacity * 2 : 16;
    e->scopes =
        scratch_array(e, e->scopes, e->blocks, e->block_capacity, sizeof *e->scopes);
  }
  e->scopes[e->blocks] = (Block){e->block};
  e->block = e->blocks++;
}

static void leave_block(Emit *e) {
  e->block = e->scopes[e->block].parent;
}

static int block_visible(Emit *e, int label_block, int from) {
  for (int block = from; block >= 0; block = e->scopes[block].parent) {
    if (block == label_block) {
      return 1;
    }
  }
  return 0;
}

static void resolve_gotos(Emit *e) {
  for (Label *g = e->gotos; g; g = g->next) {
    Label *target = NULL;
    for (Label *l = e->labels; l; l = l->next) {
      if (!strcmp(l->name, g->name) && block_visible(e, l->block, g->block)) {
        target = l;
        break;
      }
    }
    if (!target) {
      error_at(e, g->start, "no visible label '%s' for goto", g->name);
    }
    patch(e, g->at, 0, target->at);
  }
}

/* Variables */

/* Records a declared local for the function's debug scope: its source name
   and its (slot << 1) | captured encoding, exactly what the runtime's debug
   library resolves against frame locals and registers. */
static void debug_local(Emit *e, LuaVar *var) {
  push(e, &e->debug_locals, name_index(e, var->name));
  push(e, &e->debug_locals, (var->slot << 1) | (unsigned)var->captured);
}

/* The function's debug info record: [first, last, capture-name...] string
   ids, written before any instruction lowers. */
static void function_debug_info(Emit *e) {
  push(e, &e->debug_info, e->is_chunk ? 0 : source_line(e, e->source->start));
  push(e, &e->debug_info, e->is_chunk ? 0 : source_line(e, e->source->end));
  for (LuaUpvalue *upvalue = e->source->upvalues; upvalue; upvalue = upvalue->next) {
    push(e, &e->debug_info, name_index(e, upvalue->var->name));
  }
}

static void declare(Emit *e, LuaVar *var, uint32_t value) {
  if (var->captured) {
    var->slot = e->locals++;
    EMIT(e, LOCAL_NEW, var->slot, value);
  } else {
    var->slot = fresh(e);
    move(e, var->slot, value);
  }
  debug_local(e, var);
}

/* The environment table rides in the closure's last capture as a cell, so
   setfenv writes through it and every sharer sees the change immediately. */
static uint32_t environment_capture(Emit *e) {
  return e->is_chunk ? 0 : (uint32_t)e->source->nupvalues;
}

static uint32_t environment(Emit *e) {
  return TEMP(e, CAPTURE_GET, environment_capture(e));
}

/* Expressions */

static int is_multiple(LuaNode *n) {
  return n && (n->kind == LUA_CALL || n->kind == LUA_METHOD || n->kind == LUA_VARARG);
}

/* "local 'x'", "global 'f'", "field 'k'" or "upvalue 'u'" for error
   messages about the value of N, as a string index; UINT32_MAX for none. */
static uint32_t describe(Emit *e, LuaNode *n) {
  const char *kind = NULL, *name = NULL;
  switch (n->kind) {
  case LUA_LOCAL:
    kind = "local";
    name = n->var->name;
    break;
  case LUA_UPVALUE:
    kind = "upvalue";
    name = n->var->name;
    break;
  case LUA_GLOBAL:
    kind = "global";
    name = n->text;
    break;
  case LUA_INDEX:
    if (n->b->kind == LUA_STRING) {
      kind = "field";
      name = n->b->text;
    }
    break;
  case LUA_METHOD:
    kind = "method";
    name = n->text;
    break;
  default:
    break;
  }
  if (!kind) {
    return UINT32_MAX;
  }
  size_t length = strlen(kind) + strlen(name) + 4;
  char *text = resize(NULL, length, 1);
  snprintf(text, length, "%s '%s'", kind, name);
  uint32_t index = name_index(e, text);
  free(text);
  return index;
}

/* The slot of a ziran/lua module entry, as a value for CALL. */
static uint32_t entry(Emit *e, int which) {
  LuaModule *lua = e->module->lua;
  return TEMP(e, GLOBAL_GET, (uint32_t)lua->library->index,
              (uint32_t)lua->entries[which]->slot);
}

/* The slot of the math facility export, as a value for CALL. The name stays
   frontend-owned: compiled chunks bind it from the parse-time module scope,
   and a runtime chunk reads the image's export table — the generic imported
   module handling — so no loader hardcodes library export names. */
static uint32_t named_entry(Emit *e) {
  LuaModule *lua = e->module->lua;
  if (e->runtime_chunk) {
    ZxRuntime *r = e->frontend->runtime;
    ZxModule *module = &r->program.modules[lua->library->index];
    for (uint32_t j = 0; j < module->export_count; j++) {
      char *name = zx_to_utf8(r, r->program.strings[module->exports[j].name]);
      uint32_t slot = module->exports[j].slot;
      int hit = !strcmp(name, "math_open");
      free(name);
      if (hit) {
        return TEMP(e, GLOBAL_GET, (uint32_t)lua->library->index, slot);
      }
    }
    zx_error("load requires the ziran/lua math facility export in the image");
  }
  Symbol *family = frontend_find(lua->library->scope, "math_open", 0);
  if (!family) {
    source_error(&lua->library->source, 0,
                 "the ziran/lua module has no 'math_open' entry");
  }
  return TEMP(e, GLOBAL_GET, (uint32_t)lua->library->index, (uint32_t)family->slot);
}

/* Error-message operand names travel as text values; none means the
   module reports the value without a name. */
static uint32_t name_value(Emit *e, LuaNode *n) {
  uint32_t index = describe(e, n);
  return index == UINT32_MAX ? nil(e) : TEMP(e, STRING, index);
}

/* Lowers a call as a ziran/lua module entry call. The plain entries hand
   back the call's first result and the keep entries its whole pack; the
   module expands a trailing pack argument, so multi-value adjustments stay
   exact. */
static uint32_t call(Emit *e, LuaNode *n, unsigned flags) {
  int keep = flags & ZX_LUA_KEEP;
  uint32_t callee = 0, object = 0;
  if (n->kind == LUA_METHOD) {
    object = expression(e, n->a);
  } else {
    callee = expression(e, n->a);
  }
  Words args = {0};
  for (LuaNode *arg = n->list; arg; arg = arg->next) {
    if (!arg->next && is_multiple(arg)) {
      push(e, &args, arg->kind == LUA_VARARG ? e->varargs : call(e, arg, ZX_LUA_KEEP));
    } else {
      push(e, &args, expression(e, arg));
    }
  }
  Words all = {0};
  push(e, &all,
       entry(e, keep ? (n->kind == LUA_METHOD ? LUA_LIB_METHOD_KEEP : LUA_LIB_CALL_KEEP)
                     : (n->kind == LUA_METHOD ? LUA_LIB_METHOD : LUA_LIB_CALL)));
  if (n->kind == LUA_METHOD) {
    push(e, &all, object);
    push(e, &all, string(e, n->text, n->length));
  } else {
    push(e, &all, callee);
    push(e, &all, name_value(e, n->a));
  }
  for (size_t i = 0; i < args.count; i++) {
    push(e, &all, args.data[i]);
  }
  return temporary(e, ZX_OP_CALL, all.data, all.count);
}

/* Evaluates an expression that may produce several values. */
static uint32_t multiple(Emit *e, LuaNode *n) {
  if (n->kind == LUA_VARARG) {
    return e->varargs;
  }
  return call(e, n, ZX_LUA_KEEP);
}

/* Evaluates LIST into exactly COUNT registers, following Lua's adjustment. */
static void values(Emit *e, LuaNode *list, size_t count, uint32_t *out) {
  size_t i = 0;
  for (LuaNode *n = list; n; n = n->next, i++) {
    /* A single destination already gets the first value from expression(). */
    if (!n->next && is_multiple(n) && i + 1 < count) {
      uint32_t pack = multiple(e, n);
      for (size_t k = i; k < count; k++) {
        out[k] =
            TEMP(e, CALL, entry(e, LUA_LIB_SELECT), pack, number(e, (double)(k - i)));
      }
      return;
    }
    uint32_t value = expression(e, n);
    if (i < count) {
      out[i] = value;
    }
  }
  for (; i < count; i++) {
    out[i] = nil(e);
  }
}

static uint32_t function_value(Emit *e, LuaFunction *function);

static uint32_t table(Emit *e, LuaNode *n) {
  Words items = {0}, pairs = {0};
  uint32_t positional = 0;
  for (LuaNode *field = n->list; field; field = field->next) {
    if (field->kind == LUA_ITEM) {
      if (!field->next && is_multiple(field->a)) {
        /* The pack rides in the argument list; the module expands it. */
        push(e, &items, multiple(e, field->a));
      } else {
        push(e, &items, expression(e, field->a));
      }
      positional++;
    } else {
      push(e, &pairs, expression(e, field->a));
      push(e, &pairs, expression(e, field->b));
    }
  }
  Words all = {0};
  push(e, &all, entry(e, LUA_LIB_TABLE));
  push(e, &all, number(e, (double)positional));
  for (size_t i = 0; i < items.count; i++) {
    push(e, &all, items.data[i]);
  }
  for (size_t i = 0; i < pairs.count; i++) {
    push(e, &all, pairs.data[i]);
  }
  return temporary(e, ZX_OP_CALL, all.data, all.count);
}

static void concat_operands(Emit *e, LuaNode *n, Words *out) {
  if (n->kind == LUA_BINARY && n->op == LUA_OP_CONCAT) {
    concat_operands(e, n->a, out);
    concat_operands(e, n->b, out);
    return;
  }
  push(e, out, expression(e, n));
}

static int boolean_expression(const LuaNode *n) {
  return (n->kind == LUA_BINARY && n->op >= LUA_COMPARE_BASE &&
          n->op != LUA_OP_CONCAT) ||
         (n->kind == LUA_UNARY && n->op == ZX_LUA_NOT) || n->kind == LUA_TRUE ||
         n->kind == LUA_FALSE;
}

/* An expression's final temporary has no other users here. Put its value
   straight into the destination. A logical expression has several exits,
   and a reference to an existing local must remain a copy. */
static void expression_into(Emit *e, LuaNode *n, uint32_t target) {
  uint32_t first = e->registers;
  uint32_t value = expression(e, n);
  while (n->kind == LUA_PAREN) {
    n = n->a;
  }
  if (value >= first && value + 1 == e->registers && n->kind != LUA_AND &&
      n->kind != LUA_OR) {
    ZxInstruction *last = &output(e)->code[here(e) - 1];
    if (last->args[0] == value) {
      last->args[0] = target;
      e->registers--;
      return;
    }
  }
  move(e, target, value);
}

static void resolve_branches(Emit *e, Words *branches, uint32_t target) {
  for (size_t i = 0; i < branches->count; i++) {
    patch(e, branches->data[i], 1, target);
  }
}

/* All short-circuit exits in a chain of like operators select the same
   result. Jump straight to its consumer instead of retesting the selected
   value at each enclosing node. Preserve Lua's actual operand, including nil. */
static void logical_chain(Emit *e, LuaNode *n, uint32_t result, Words *exits) {
  if (n->a->kind == n->kind) {
    logical_chain(e, n->a, result, exits);
  } else {
    expression_into(e, n->a, result);
  }
  uint32_t test = result;
  if (n->kind == LUA_OR) {
    test =
        TEMP(e, CALL, entry(e, LUA_LIB_UNARY), number(e, (double)ZX_LUA_NOT), result);
  } else if (!boolean_expression(n->a)) {
    test = TEMP(e, CALL, entry(e, LUA_LIB_TEST), result);
  }
  push(e, exits, EMIT(e, BRANCH, test, 0));
  expression_into(e, n->b, result);
}

static uint32_t logical(Emit *e, LuaNode *n) {
  Words exits = {0};
  uint32_t result = fresh(e);
  logical_chain(e, n, result, &exits);
  resolve_branches(e, &exits, here(e));
  return result;
}

static uint32_t require_value(Emit *e, LuaNode *n) {
  SourceModule *m = n->module;
  ZxProgram *p = &e->frontend->runtime->program;
  if (m->lua) {
    return TEMP(e, GLOBAL_GET, (uint32_t)m->index, MODULE_RESULT);
  }
  ZxModule *module = &p->modules[m->index];
  Words all = {0};
  uint32_t result = fresh(e);
  push(e, &all, result);
  Words fields = {0};
  for (uint32_t i = 0; i < module->export_count; i++) {
    push(e, &fields, module->exports[i].name);
    push(e, &fields, TEMP(e, GLOBAL_GET, (uint32_t)m->index, module->exports[i].slot));
  }
  for (size_t i = 0; i < fields.count; i++) {
    push(e, &all, fields.data[i]);
  }
  emit_words(e, ZX_OP_OBJECT, all.data, all.count);
  return result;
}

static uint32_t expression(Emit *e, LuaNode *n) {
  switch (n->kind) {
  case LUA_NIL:
    return nil(e);
  case LUA_TRUE:
    return TEMP(e, BOOLEAN, 1);
  case LUA_FALSE:
    return TEMP(e, BOOLEAN, 0);
  case LUA_NUMBER:
    return number(e, n->number);
  case LUA_STRING:
    return string(e, n->text, n->length);
  case LUA_VARARG:
    return TEMP(e, CALL, entry(e, LUA_LIB_SELECT), e->varargs, number(e, 0));
  case LUA_FUNCTION:
    return function_value(e, n->function);
  case LUA_TABLE:
    return table(e, n);
  case LUA_BINARY:
    if (n->op == LUA_OP_CONCAT) {
      Words operands = {0};
      concat_operands(e, n, &operands);
      Words all = {0};
      push(e, &all, entry(e, LUA_LIB_CONCAT));
      for (size_t i = 0; i < operands.count; i++) {
        push(e, &all, operands.data[i]);
      }
      return temporary(e, ZX_OP_CALL, all.data, all.count);
    } else {
      uint32_t a = expression(e, n->a), b = expression(e, n->b);
      if (n->op >= LUA_COMPARE_BASE) {
        /* The op number rides as an argument so condition() can flip
           equality and inequality by rewriting it in place. */
        uint32_t op = number(e, (double)(n->op - LUA_COMPARE_BASE));
        return TEMP(e, CALL, entry(e, LUA_LIB_COMPARE), op, a, b);
      }
      uint32_t left = name_value(e, n->a), right = name_value(e, n->b);
      return TEMP(e, CALL, entry(e, LUA_LIB_ARITH), number(e, (double)n->op), a, b,
                  left, right);
    }
  case LUA_UNARY: {
    uint32_t a = expression(e, n->a);
    return TEMP(e, CALL, entry(e, LUA_LIB_UNARY), number(e, (double)n->op), a);
  }
  case LUA_AND:
  case LUA_OR:
    return logical(e, n);
  case LUA_LOCAL:
    return n->var->captured ? TEMP(e, LOCAL_GET, n->var->slot) : n->var->slot;
  case LUA_UPVALUE:
    return TEMP(e, CAPTURE_GET, (uint32_t)n->upvalue);
  case LUA_GLOBAL: {
    uint32_t key = string(e, n->text, n->length);
    return TEMP(e, CALL, entry(e, LUA_LIB_INDEX), environment(e), key, nil(e));
  }
  case LUA_INDEX: {
    uint32_t object = expression(e, n->a), key = expression(e, n->b);
    return TEMP(e, CALL, entry(e, LUA_LIB_INDEX), object, key, name_value(e, n->a));
  }
  case LUA_CALL:
  case LUA_METHOD:
    return call(e, n, 0);
  case LUA_REQUIRE:
    return require_value(e, n);
  case LUA_PAREN:
    return expression(e, n->a);
  default:
    error_at(e, n->start, "%s", "unsupported Lua expression");
  }
}

/* A condition needs control flow only. Branch directly from each operand
   without materializing the selected value of every enclosing and/or. */
static void condition(Emit *e, LuaNode *n, int when_true, Words *exits) {
  if (n->kind == LUA_PAREN) {
    condition(e, n->a, when_true, exits);
    return;
  }
  if (n->kind == LUA_UNARY && n->op == ZX_LUA_NOT) {
    condition(e, n->a, !when_true, exits);
    return;
  }
  if (n->kind == LUA_AND || n->kind == LUA_OR) {
    Words skip = {0};
    int short_circuit = n->kind == LUA_OR;
    condition(e, n->a, short_circuit, short_circuit == when_true ? exits : &skip);
    condition(e, n->b, when_true, exits);
    resolve_branches(e, &skip, here(e));
    return;
  }
  if (when_true && n->kind == LUA_BINARY &&
      (n->op == LUA_COMPARE_BASE + ZX_LUA_EQ ||
       n->op == LUA_COMPARE_BASE + ZX_LUA_NE)) {
    /* Only equality has an exact inverse even with NaN and metamethods:
       branch on the opposite comparison instead of negating the result. */
    uint32_t a = expression(e, n->a), b = expression(e, n->b);
    int inverse = n->op == LUA_COMPARE_BASE + ZX_LUA_EQ ? ZX_LUA_NE : ZX_LUA_EQ;
    uint32_t op = number(e, (double)inverse);
    uint32_t test = TEMP(e, CALL, entry(e, LUA_LIB_COMPARE), op, a, b);
    push(e, exits, EMIT(e, BRANCH, test, 0));
    return;
  }
  uint32_t test = expression(e, n);
  if (when_true) {
    test = TEMP(e, CALL, entry(e, LUA_LIB_UNARY), number(e, (double)ZX_LUA_NOT), test);
  } else if (!boolean_expression(n)) {
    test = TEMP(e, CALL, entry(e, LUA_LIB_TEST), test);
  }
  push(e, exits, EMIT(e, BRANCH, test, 0));
}

/* Statements */

static void assign(Emit *e, LuaNode *target, uint32_t object, uint32_t key,
                   uint32_t value) {
  switch (target->kind) {
  case LUA_LOCAL:
    if (target->var->captured) {
      EMIT(e, LOCAL_SET, target->var->slot, value);
    } else {
      move(e, target->var->slot, value);
    }
    break;
  case LUA_UPVALUE:
    EMIT(e, CAPTURE_SET, (uint32_t)target->upvalue, value);
    break;
  case LUA_GLOBAL:
  case LUA_INDEX:
    TEMP(e, CALL, entry(e, LUA_LIB_SET_INDEX), object, key, value, nil(e));
    break;
  default:
    error_at(e, target->start, "%s", "cannot assign here");
  }
}

/* A plain local is read straight from its register. In a multiple
   assignment, copy such reads when one of the targets is that local, so every
   value, table and key is evaluated before anything is assigned. */
static uint32_t stable(Emit *e, LuaNode *targets, uint32_t value) {
  for (LuaNode *t = targets; t; t = t->next) {
    if (t->kind == LUA_LOCAL && !t->var->captured && t->var->slot == value) {
      uint32_t copy = fresh(e);
      move(e, copy, value);
      return copy;
    }
  }
  return value;
}

static void assignment(Emit *e, LuaNode *n) {
  /* Keep the explicit accumulator move used by ZX loop reductions. */
  if (!e->loop && !n->a->next && n->a->kind == LUA_LOCAL && !n->a->var->captured &&
      n->list && !n->list->next) {
    expression_into(e, n->list, n->a->var->slot);
    return;
  }
  size_t count = 0;
  for (LuaNode *t = n->a; t; t = t->next) {
    count++;
  }
  uint32_t local[3];
  uint32_t *objects =
      count <= 1 ? local : scratch_array(e, NULL, 0, count, 3 * sizeof *objects);
  uint32_t *keys = objects + count;
  uint32_t *results = keys + count;
  size_t i = 0;
  for (LuaNode *t = n->a; t; t = t->next, i++) {
    objects[i] = keys[i] = 0;
    if (t->kind == LUA_INDEX) {
      objects[i] = expression(e, t->a);
      keys[i] = expression(e, t->b);
    } else if (t->kind == LUA_GLOBAL) {
      objects[i] = environment(e);
      keys[i] = string(e, t->text, t->length);
    }
  }
  values(e, n->list, count, results);
  if (count > 1) {
    for (i = 0; i < count; i++) {
      objects[i] = stable(e, n->a, objects[i]);
      keys[i] = stable(e, n->a, keys[i]);
      results[i] = stable(e, n->a, results[i]);
    }
  }
  i = 0;
  for (LuaNode *t = n->a; t; t = t->next, i++) {
    assign(e, t, objects[i], keys[i], results[i]);
  }
}

static void local_statement(Emit *e, LuaNode *n) {
  if (n->vars && !n->vars->next && !n->vars->captured && n->list && !n->list->next) {
    n->vars->slot = fresh(e);
    debug_local(e, n->vars);
    expression_into(e, n->list, n->vars->slot);
    return;
  }
  size_t count = 0;
  for (LuaVar *v = n->vars; v; v = v->next) {
    count++;
    if (!v->captured) {
      v->slot = fresh(e);
    }
  }
  uint32_t local;
  uint32_t *results =
      count <= 1 ? &local : scratch_array(e, NULL, 0, count, sizeof *results);
  values(e, n->list, count, results);
  size_t i = 0;
  for (LuaVar *v = n->vars; v; v = v->next, i++) {
    if (v->captured) {
      declare(e, v, results[i]);
    } else {
      move(e, v->slot, results[i]);
      debug_local(e, v);
    }
  }
}

/* Registers that a statement's new locals keep after it ends. */
static uint32_t kept_registers(LuaNode *n) {
  uint32_t kept = 0;
  if (n->kind == LUA_LOCAL_STATEMENT || n->kind == LUA_LOCAL_FUNCTION) {
    for (LuaVar *v = n->vars; v; v = v->next) {
      kept += !v->captured;
      if (n->kind == LUA_LOCAL_FUNCTION) {
        break;
      }
    }
  }
  return kept;
}

static void local_function(Emit *e, LuaNode *n) {
  LuaVar *var = n->vars;
  if (var->captured) {
    var->slot = e->locals++;
    EMIT(e, LOCAL_NEW, var->slot, nil(e));
    uint32_t value = function_value(e, n->list->function);
    EMIT(e, LOCAL_SET, var->slot, value);
  } else {
    var->slot = fresh(e);
    move(e, var->slot, function_value(e, n->list->function));
  }
}

/* return f(...) reuses the caller's C stack: the module entry returns a
   tail-call request that zx_call_values follows. */
static void tail_call(Emit *e, LuaNode *n) {
  Words args = {0};
  uint32_t object = 0, callee = 0;
  if (n->kind == LUA_METHOD) {
    object = expression(e, n->a);
  } else {
    callee = expression(e, n->a);
  }
  for (LuaNode *arg = n->list; arg; arg = arg->next) {
    if (!arg->next && is_multiple(arg)) {
      push(e, &args, multiple(e, arg));
    } else {
      push(e, &args, expression(e, arg));
    }
  }
  Words all = {0};
  push(e, &all, entry(e, n->kind == LUA_METHOD ? LUA_LIB_METHOD_TAIL : LUA_LIB_TAIL));
  if (n->kind == LUA_METHOD) {
    push(e, &all, object);
    push(e, &all, string(e, n->text, n->length));
  } else {
    push(e, &all, callee);
    push(e, &all, name_value(e, n->a));
  }
  for (size_t i = 0; i < args.count; i++) {
    push(e, &all, args.data[i]);
  }
  uint32_t result = temporary(e, ZX_OP_CALL, all.data, all.count);
  EMIT(e, RETURN, result);
}

static void return_statement(Emit *e, LuaNode *n) {
  if (e->is_chunk && !e->runtime_chunk) {
    if (n->list) {
      uint32_t value = is_multiple(n->list) && n->list->kind != LUA_VARARG
                           ? TEMP(e, CALL, entry(e, LUA_LIB_SELECT),
                                  multiple(e, n->list), number(e, 0))
                           : expression(e, n->list);
      for (LuaNode *rest = n->list->next; rest; rest = rest->next) {
        expression(e, rest);
      }
      EMIT(e, GLOBAL_SET, (uint32_t)e->module->index, MODULE_RESULT, value);
      EMIT(e, RETURN, value);
      return;
    }
    EMIT(e, RETURN, nil(e));
    return;
  }
  if (!n->list) {
    EMIT(e, RETURN, TEMP(e, CALL, entry(e, LUA_LIB_VALUES)));
    return;
  }
  if (!n->list->next && (n->list->kind == LUA_CALL || n->list->kind == LUA_METHOD)) {
    tail_call(e, n->list);
    return;
  }
  if (!n->list->next) {
    uint32_t value =
        is_multiple(n->list) ? multiple(e, n->list) : expression(e, n->list);
    EMIT(e, RETURN, value);
    return;
  }
  Words all = {0};
  push(e, &all, entry(e, LUA_LIB_VALUES));
  for (LuaNode *v = n->list; v; v = v->next) {
    if (!v->next && is_multiple(v)) {
      push(e, &all, multiple(e, v));
    } else {
      push(e, &all, expression(e, v));
    }
  }
  EMIT(e, RETURN, temporary(e, ZX_OP_CALL, all.data, all.count));
}

static void enter_loop(Emit *e, Loop *loop) {
  *loop = (Loop){.parent = e->loop};
  e->loop = loop;
}

static void leave_loop(Emit *e, Loop *loop, uint32_t end) {
  for (size_t i = 0; i < loop->breaks.count; i++) {
    patch(e, loop->breaks.data[i], 0, end);
  }
  e->loop = loop->parent;
}

/* Registers from MARK on hold only values of finished statements; clearing
   them lets the collector free those values and empties weak table slots. */
static void clear_registers(Emit *e, uint32_t mark) {
  if (e->registers > mark) {
    EMIT(e, CLEAR, mark, e->registers - mark);
  }
}

static void scoped_block(Emit *e, LuaNode *statements) {
  enter_block(e);
  uint32_t mark = e->registers;
  lower_block(e, statements);
  clear_registers(e, mark);
  leave_block(e);
}

static void if_statement(Emit *e, LuaNode *n) {
  Words skip = {0};
  condition(e, n->a, 0, &skip);
  scoped_block(e, n->b->a);
  if (!n->c) {
    resolve_branches(e, &skip, here(e));
    return;
  }
  uint32_t done = jump(e);
  resolve_branches(e, &skip, here(e));
  if (n->c->kind == LUA_IF) {
    if_statement(e, n->c);
  } else {
    scoped_block(e, n->c->a);
  }
  patch(e, done, 0, here(e));
}

static void while_statement(Emit *e, LuaNode *n) {
  Loop loop;
  uint32_t start = here(e);
  mark_line(e, n->a->start);
  Words exits = {0};
  condition(e, n->a, 0, &exits);
  enter_loop(e, &loop);
  scoped_block(e, n->b->a);
  EMIT(e, JUMP, start);
  resolve_branches(e, &exits, here(e));
  leave_loop(e, &loop, here(e));
}

static void repeat_statement(Emit *e, LuaNode *n) {
  Loop loop;
  uint32_t start = here(e);
  enter_loop(e, &loop);
  enter_block(e);
  lower_block(e, n->b->a);
  mark_line(e, n->a->start);
  Words repeat = {0};
  condition(e, n->a, 0, &repeat);
  leave_block(e);
  resolve_branches(e, &repeat, start);
  leave_loop(e, &loop, here(e));
}

/* Numeric for bounds coerce through the ziran/lua module entry, a plain
   dynamic call with no guard and no fallback. The module names the
   offending part when a bound is not a number. */
static uint32_t for_number(Emit *e, LuaNode *n, uint32_t operand) {
  if (n->kind == LUA_NUMBER) {
    return number(e, n->number);
  }
  uint32_t value = expression(e, n);
  return TEMP(e, CALL, entry(e, LUA_LIB_FOR_NUMBER), value, number(e, operand));
}

static void numeric_for(Emit *e, LuaNode *n) {
  uint32_t start = for_number(e, n->a, 0);
  uint32_t limit = for_number(e, n->b, 1);
  uint32_t step = n->c ? for_number(e, n->c, 2) : number(e, 1);
  uint32_t counter = fresh(e);
  move(e, counter, start);
  uint32_t zero = number(e, 0);
  uint32_t ascending = TEMP(e, BINARY, BINARY_GREATER, step, zero);
  Loop loop;
  uint32_t top = here(e);
  uint32_t proceed = fresh(e);
  uint32_t descending = EMIT(e, BRANCH, ascending, 0);
  move(e, proceed, TEMP(e, BINARY, BINARY_LESS_EQUAL, counter, limit));
  uint32_t tested = jump(e);
  patch(e, descending, 1, here(e));
  move(e, proceed, TEMP(e, BINARY, BINARY_GREATER_EQUAL, counter, limit));
  patch(e, tested, 0, here(e));
  uint32_t exit = EMIT(e, BRANCH, proceed, 0);
  enter_loop(e, &loop);
  enter_block(e);
  uint32_t mark = e->registers;
  declare(e, n->vars, counter);
  lower_block(e, n->d->a);
  clear_registers(e, mark);
  leave_block(e);
  move(e, counter, TEMP(e, BINARY, BINARY_ADD, counter, step));
  EMIT(e, JUMP, top);
  patch(e, exit, 1, here(e));
  leave_loop(e, &loop, here(e));
}

static void generic_for(Emit *e, LuaNode *n) {
  uint32_t state[3];
  values(e, n->list, 3, state);
  uint32_t control = fresh(e);
  move(e, control, state[2]);
  Loop loop;
  uint32_t top = here(e);
  mark_line(e, n->start);
  uint32_t results =
      TEMP(e, CALL, entry(e, LUA_LIB_CALL_KEEP), state[0], nil(e), state[1], control);
  uint32_t first = TEMP(e, CALL, entry(e, LUA_LIB_SELECT), results, number(e, 0));
  uint32_t more = TEMP(e, CALL, entry(e, LUA_LIB_COMPARE), number(e, (double)ZX_LUA_NE),
                       first, nil(e));
  uint32_t exit = EMIT(e, BRANCH, more, 0);
  move(e, control, first);
  enter_loop(e, &loop);
  enter_block(e);
  uint32_t mark = e->registers;
  uint32_t index = 0;
  for (LuaVar *var = n->vars; var; var = var->next, index++) {
    declare(e, var,
            index ? TEMP(e, CALL, entry(e, LUA_LIB_SELECT), results,
                         number(e, (double)index))
                  : first);
  }
  lower_block(e, n->d->a);
  clear_registers(e, mark);
  leave_block(e);
  EMIT(e, JUMP, top);
  patch(e, exit, 1, here(e));
  leave_loop(e, &loop, here(e));
}

static void statement(Emit *e, LuaNode *n) {
  mark_line(e, n->start);
  switch (n->kind) {
  case LUA_LOCAL_STATEMENT:
    local_statement(e, n);
    break;
  case LUA_LOCAL_FUNCTION:
    local_function(e, n);
    break;
  case LUA_ASSIGN:
    assignment(e, n);
    break;
  case LUA_CALL_STATEMENT:
    if (n->a->kind == LUA_REQUIRE) {
      require_value(e, n->a);
    } else {
      call(e, n->a, 0);
    }
    break;
  case LUA_DO:
    scoped_block(e, n->a);
    break;
  case LUA_WHILE:
    while_statement(e, n);
    break;
  case LUA_REPEAT:
    repeat_statement(e, n);
    break;
  case LUA_IF:
    if_statement(e, n);
    break;
  case LUA_NUMERIC_FOR:
    numeric_for(e, n);
    break;
  case LUA_GENERIC_FOR:
    generic_for(e, n);
    break;
  case LUA_RETURN:
    return_statement(e, n);
    break;
  case LUA_BREAK:
    if (!e->loop) {
      error_at(e, n->start, "%s", "no loop to break");
    }
    push(e, &e->loop->breaks, jump(e));
    break;
  case LUA_GOTO: {
    Label *g = source_alloc(e->scratch, sizeof *g);
    *g = (Label){n->text, e->block, jump(e), n->start, e->gotos};
    e->gotos = g;
    break;
  }
  case LUA_LABEL: {
    for (Label *l = e->labels; l; l = l->next) {
      if (!strcmp(l->name, n->text) && l->block == e->block) {
        error_at(e, n->start, "label '%s' already defined", n->text);
      }
    }
    Label *l = source_alloc(e->scratch, sizeof *l);
    *l = (Label){n->text, e->block, here(e), n->start, e->labels};
    e->labels = l;
    break;
  }
  default:
    error_at(e, n->start, "%s", "unsupported Lua statement");
  }
}

static void lower_block(Emit *e, LuaNode *statements) {
  /* A statement keeps only its new, uncaptured locals, allocated before
     its temporaries. Reuse the rest, retaining the peak for the frame size
     and for the CLEAR that releases the block's roots on exit. */
  uint32_t peak = e->registers;
  for (LuaNode *n = statements; n; n = n->next) {
    uint32_t mark = e->registers;
    statement(e, n);
    if (e->registers > peak) {
      peak = e->registers;
    }
    if (peak > e->peak) {
      e->peak = peak;
    }
    e->registers = mark + kept_registers(n);
    if (e->registers < e->cell_end) {
      e->registers = e->cell_end;
    }
  }
  e->registers = peak;
}

/* Functions */

static void start_function(Emit *e, Frontend *f, SourceModule *m, LuaFunction *source,
                           int is_chunk, Arena *scratch) {
  *e = (Emit){.scratch = scratch,
              .frontend = f,
              .module = m,
              .source = source,
              .is_chunk = is_chunk};
  ZxProgram *p = &f->runtime->program;
  e->index = p->function_count++;
  p->functions = resize(p->functions, p->function_count, sizeof *p->functions);
  ZxFunction *fn = output(e);
  *fn = (ZxFunction){.name = frontend_name(f, source->name),
                     .module = (uint32_t)m->index,
                     .result = ZX_RESULT_PACK};
  e->block = -1;
  enter_block(e);
}

static void finish_function(Emit *e) {
  if (e->is_chunk && !e->runtime_chunk) {
    EMIT(e, RETURN, nil(e));
  } else {
    EMIT(e, RETURN, TEMP(e, CALL, entry(e, LUA_LIB_VALUES)));
  }
  resolve_gotos(e);
  ZxFunction *fn = output(e);
  fn->registers = e->registers;
  fn->locals = e->locals;
  /* One extra capture: the environment cell every function shares. */
  fn->captures = (uint32_t)e->source->nupvalues + 1;
  /* The Emit is a stack object, so the function owns copies of its debug
     metadata. The scope record keeps the [line, position] header the debug
     library skips past; position stays 0 for the function entry scope. */
  if (e->debug_info.count) {
    fn->debug_info = resize(NULL, e->debug_info.count, sizeof *fn->debug_info);
    memcpy(fn->debug_info,
           e->debug_info.count < 8 ? e->debug_info.small : e->debug_info.data,
           e->debug_info.count * sizeof *fn->debug_info);
    fn->debug_info_count = (uint32_t)e->debug_info.count;
  }
  if (e->debug_locals.count) {
    fn->debug_scope = resize(NULL, e->debug_locals.count + 2, sizeof *fn->debug_scope);
    fn->debug_scope[0] = 0;
    fn->debug_scope[1] = 0;
    memcpy(fn->debug_scope + 2,
           e->debug_locals.count < 8 ? e->debug_locals.small : e->debug_locals.data,
           e->debug_locals.count * sizeof *fn->debug_scope);
    fn->debug_scope_len = (uint32_t)(e->debug_locals.count + 2);
  }
}

static void prologue(Emit *e) {
  uint32_t index = 0;
  for (LuaVar *param = e->source->params; param; param = param->next, index++) {
    uint32_t argument = TEMP(e, ARGUMENT, index);
    if (param->captured) {
      declare(e, param, argument);
    } else {
      param->slot = argument;
      debug_local(e, param);
    }
  }
  if (e->source->vararg) {
    e->varargs = TEMP(e, VARARGS, (uint32_t)e->source->nparams);
  }
}

static uint32_t function_value(Emit *e, LuaFunction *function) {
  Emit child;
  start_function(&child, e->frontend, e->module, function, 0, e->scratch);
  child.lines = e->lines;
  child.line_count = e->line_count;
  function_debug_info(&child);
  prologue(&child);
  lower_block(&child, function->body);
  finish_function(&child);
  Words args = {0};
  push(e, &args, child.index);
  /* ZX01 closure operands are cell references, not dynamic values. Keep
     their slots disjoint from every past and future debug-visible local. */
  if (e->registers < e->peak) {
    e->registers = e->peak;
  }
  for (LuaUpvalue *u = function->upvalues; u; u = u->next) {
    push(e, &args,
         u->from_parent_local ? TEMP(e, CELL_LOCAL, u->var->slot)
                              : TEMP(e, CELL_CAPTURE, (uint32_t)u->parent_index));
  }
  /* The child receives its own environment cell seeded from the defining
     function's current environment, so setfenv on either diverges after
     creation just like Lua 5.1 environments do. */
  uint32_t environment = TEMP(e, CAPTURE_GET, environment_capture(e));
  uint32_t cell = e->locals++;
  EMIT(e, LOCAL_NEW, cell, environment);
  push(e, &args, TEMP(e, CELL_LOCAL, cell));
  e->cell_end = e->registers;
  uint32_t result = temporary(e, ZX_OP_CLOSURE, args.data, args.count);
  return result;
}

/* A global X provided by a module whose native.json has "lua": {"global":
   "X", "open": ..., "run": ...} is opened before the chunk runs; the entry
   module calls its run function after its chunk. */
static void global_modules(Emit *e, LuaModule *lua, int after) {
  for (size_t i = 0; i < lua->global_count; i++) {
    LuaGlobal *global = &lua->globals[i];
    const char *function = after ? global->run : global->open;
    if (!function) {
      continue;
    }
    uint32_t fn = TEMP(e, NATIVE, name_index(e, function));
    if (after) {
      TEMP(e, CALL, fn);
    } else {
      TEMP(e, CALL, fn, e->environment);
    }
  }
}

/* Referencing load, loadfile, loadstring or dofile links the Lua frontend:
   native.json selects its sources when these natives appear in a program. */
static const char *const loaders[][2] = {{"dofile", "lua.dofile"},
                                         {"load", "lua.load"},
                                         {"loadfile", "lua.loadfile"},
                                         {"loadstring", "lua.loadstring"}};

static void load_references(Emit *e, LuaModule *lua) {
  for (size_t i = 0; i < lua->global_count; i++) {
    for (size_t j = 0; j < sizeof loaders / sizeof loaders[0]; j++) {
      if (!strcmp(lua->globals[i].name, loaders[j][0])) {
        TEMP(e, NATIVE, name_index(e, loaders[j][1]));
      }
    }
  }
}

void lua_lower(Frontend *f, SourceModule *m, int runtime_chunk) {
  LuaModule *lua = m->lua;
  ZxProgram *p = &f->runtime->program;
  Emit e;
  /* Dynamic load can abandon nested emitters on a syntax error. Its caller
     releases the frontend arena on both success and failure. For a static
     build release temporary storage as soon as the module is lowered. */
  Arena scratch = {0};
  start_function(&e, f, m, lua->chunk, 1, runtime_chunk ? &f->arena : &scratch);
  e.runtime_chunk = runtime_chunk;
  /* Debug records need source line numbers: index every line start. */
  size_t count = 1;
  for (size_t i = 0; i < m->source.length; i++) {
    count += m->source.text[i] == '\n';
  }
  size_t *lines = scratch_array(&e, NULL, 0, count, sizeof *lines);
  lines[0] = 0;
  size_t at = 1;
  for (size_t i = 0; i < m->source.length; i++) {
    if (m->source.text[i] == '\n') {
      lines[at++] = i + 1;
    }
  }
  e.lines = lines;
  e.line_count = count;
  function_debug_info(&e);
  ZxModule *module = &p->modules[m->index];
  module->init = e.index;
  module->slots = MODULE_SLOTS;
  /* The chunk resolves its environment through its first capture: it starts
     empty so lua.open creates the globals, while load can provide one. */
  uint32_t open = TEMP(&e, NATIVE, name_index(&e, "lua.open"));
  e.environment = TEMP(&e, CAPTURE_GET, 0);
  /* Retain the pre-open capture: after CAPTURE_SET below it would read back
     the opened table, and the module entry needs the original to recognize
     provided environments. */
  uint32_t provided = e.environment;
  e.environment = TEMP(&e, CALL, open, provided);
  EMIT(&e, GLOBAL_SET, (uint32_t)m->index, MODULE_ENVIRONMENT, e.environment);
  EMIT(&e, CAPTURE_SET, 0, e.environment);
  /* The ziran/lua module owns the math library: each chunk binds the family
     through its export, passing its environment and the pre-open capture.
     Provided environments reuse verbatim (no binding), the first setup binds
     math once and records package.loaded, and no later chunk re-binds after
     user deletions. Dynamic _G/rawget/_ENV reachability needs no source
     reference, so the call runs unconditionally. The facility name stays
     frontend-owned and resolves through generic module export handling. */
  TEMP(&e, CALL, named_entry(&e), e.environment, provided);
  load_references(&e, lua);
  global_modules(&e, lua, 0);
  prologue(&e);
  for (LuaNode *n = lua->chunk->body; n; n = n->next) {
    uint32_t mark = e.registers;
    statement(&e, n);
    clear_registers(&e, mark + kept_registers(n));
  }
  if (f->entry == m) {
    global_modules(&e, lua, 1);
  }
  finish_function(&e);
  module = &p->modules[m->index];
  module->exports = resize(NULL, 1, sizeof *module->exports);
  module->exports[0] =
      (ZxExport){frontend_name(f, "default"), MODULE_RESULT, 255, UINT32_MAX};
  module->export_count = 1;
  source_free(&scratch);
}
