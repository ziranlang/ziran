#include "c99.h"
#include "../emit.h"
#include "../../zx/numeric_views.h"
#include "../../zx/opcodes.h"
#include "../../zx/ops01.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lowering for the portable C99 target. Every function becomes typed ZX
 * code over the runtime's linear memory: integers and floats live in typed
 * registers, a pointer is an i32 byte offset and an aggregate value is the
 * address of its first byte. zx_value and function values stay dynamic. The
 * same image runs on the native interpreter, native code and the browser
 * engine; unsupported constructs fail with exact locations. */

enum {
  BIN_ADD = 0,
  BIN_SUB = 1,
  BIN_MUL = 2,
  BIN_DIV = 3,
  BIN_MOD = 4,
  BIN_POW = 5,
  BIN_EQ = 6,
  BIN_NE = 7,
  BIN_LT = 8,
  BIN_LE = 9,
  BIN_GT = 10,
  BIN_GE = 11,
  BIN_BAND = 12,
  BIN_BOR = 13,
  BIN_BXOR = 14,
  BIN_SHL = 15,
  BIN_ASHR = 16,
  BIN_LSHR = 17
};

enum { UNARY_NOT = 0, UNARY_NEG = 1, UNARY_POS = 2, UNARY_COMPLEMENT = 3 };

/* Only images with nonlocal jumps use the shared jump slot. The linker
 * removes unused slots. */
enum { SLOT_STATIC_BLOCK, SLOT_JUMP, SLOT_HELPERS };

/* Dynamic helpers in the image: bind and partial create closures over the
 * callback and forward bodies. */
enum {
  HELPER_VALUE_BIND,
  HELPER_VALUE_CALLBACK,
  HELPER_VALUE_PARTIAL,
  HELPER_VALUE_FORWARD,
  HELPER_COUNT
};

static const char *const helper_names[HELPER_COUNT] = {
    "__c_value_bind", "__c_value_callback", "__c_value_partial", "__c_value_forward"};

typedef struct {
  uint32_t *data;
  size_t count, capacity;
} CWords;

static void words_push(CWords *w, uint32_t value) {
  if (w->count == w->capacity) {
    w->capacity = w->capacity ? w->capacity * 2 : 8;
    w->data = realloc(w->data, w->capacity * sizeof *w->data);
    if (!w->data) {
      zx_error("out of memory");
    }
  }
  w->data[w->count++] = value;
}

static void words_free(CWords *w) {
  free(w->data);
  w->data = NULL;
  w->count = w->capacity = 0;
}

/* Static data entries: initialized variables and string literals laid out in
 * the unit's static area of linear memory with C alignment. */
typedef struct CStatic CStatic;

struct CStatic {
  CVar *var; /* NULL for string literals */
  CExpr *init;
  size_t offset;
  const char *text;
  size_t length;
  size_t unit;
  CStatic *next;
};

typedef struct {
  Frontend *frontend;
  SourceModule *module;
  C99 *c;
  ZxProgram *program;
  ZxModule *zm;
  CStatic *statics, *statics_tail;
  size_t static_bytes;
  uint32_t slots; /* one static slot plus helpers plus functions */
  uint32_t shared_module;
  int nonlocal_jumps;
  CFn *exit_handlers;
} CModule;

typedef struct CLoopCtx CLoopCtx;

struct CLoopCtx {
  CLoopCtx *parent;
  CWords breaks, continues;
  uint64_t *case_values;
  CType *switch_type;
  uint32_t *case_positions, *case_jumps;
  size_t case_count, case_capacity;
  int has_default;
  uint32_t default_position;
  int is_switch;
};

typedef struct CLabelNode CLabelNode;

struct CLabelNode {
  const char *name;
  int block;
  uint32_t at;
  CLabelNode *next;
};

typedef struct Emit Emit;

struct Emit {
  CodeBuffer code;
  Frontend *frontend;
  SourceModule *module;
  CModule *m;
  CFn *fn;
  uint32_t index, registers, reserved, peak;
  size_t line;
  CLoopCtx *loops;
  CLoopCtx *switch_ctx;
  CLabelNode *labels, *gotos;
  uint32_t frame;
  CWords unwind, continuations;
  int *parents;
  int block, blocks, block_capacity;
  /* Linear memory: the static base and frame registers, the aggregate
     result address and the frame size, all defined by the prologue. */
  uint32_t static_reg, frame_reg, sret_reg;
  size_t frame_bytes;
  int static_used;
};

static ZxFunction *output(Emit *e) {
  return &e->m->program->functions[e->index];
}

static void *resize_array(void *p, size_t count, size_t size) {
  p = realloc(p, (count ? count : 1) * size);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static uint32_t emit_words(Emit *e, uint32_t op, const uint32_t *args, size_t count) {
  return append_instruction(&e->code, output(e), op, args, count, 0, 0);
}

#define EMIT(e, op, ...)                                                               \
  emit_words(e, ZX_OP_##op, (uint32_t[]){__VA_ARGS__},                                 \
             sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t fresh(Emit *e) {
  uint32_t reg = e->registers++;
  if (e->registers > e->peak) {
    e->peak = e->registers;
  }
  return reg;
}

static uint32_t temporary(Emit *e, uint32_t op, const uint32_t *args, size_t count) {
  uint32_t reg = fresh(e);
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

static uint32_t number(Emit *e, double value) {
  uint64_t bits;
  memcpy(&bits, &value, 8);
  return TEMP(e, NUMBER, (uint32_t)bits, (uint32_t)(bits >> 32));
}

static uint32_t undefined_value(Emit *e) {
  return TEMP(e, UNDEFINED);
}

static uint32_t string_index(Emit *e, const char *text, size_t length) {
  uint16_t *units = resize_array(NULL, length, sizeof *units);
  for (size_t i = 0; i < length; i++) {
    units[i] = (unsigned char)text[i];
  }
  uint32_t index = frontend_units(e->frontend, units, length);
  free(units);
  return index;
}

/* A NUL ends the C string even if the literal contains trailing bytes. */
static int ascii_literal(const char *text, size_t size, size_t *length) {
  size_t n = 0;
  while (n < size && text[n]) {
    if ((unsigned char)text[n] >= 128) {
      return 0;
    }
    n++;
  }
  *length = n;
  return 1;
}

/* Named static artwork and keys can use the same ZX string as a literal.
 * A const pointer can still point into mutable storage. Only fold the array
 * itself, with nonvolatile elements and a terminator inside its extent. */
static const char *constant_ascii(CExpr *arg, size_t *length) {
  CExpr *literal = arg;
  size_t capacity = SIZE_MAX;
  if (arg->kind == CX_NAME) {
    CVar *var = (CVar *)arg->cast;
    CType *type = var->type;
    if (var->storage != 1 || !var->init || type->kind != C_ARRAY ||
        type->base->qualifiers != C_QUAL_CONST) {
      return NULL;
    }
    literal = c99_string_initializer(type, var->init);
    capacity = type->count;
  }
  if (!literal || literal->kind != CX_STRING || c99_width(literal->type->base) != 1 ||
      !ascii_literal(literal->text, literal->length, length) || *length >= capacity) {
    return NULL;
  }
  return literal->text;
}

static uint32_t name_index(Emit *e, const char *text) {
  return string_index(e, text, strlen(text));
}

/* Keep C bytes distinct from UTF-8 decoding, including embedded zeroes. */
static uint32_t byte_string(Emit *e, const char *bytes, size_t length, size_t padding) {
  size_t count = length + padding;
  uint16_t *units = resize_array(NULL, count, sizeof *units);
  for (size_t i = 0; i < length; i++) {
    units[i] = (unsigned char)bytes[i];
  }
  for (size_t i = length; i < count; i++) {
    units[i] = 0;
  }
  uint32_t index = frontend_units(e->frontend, units, count);
  free(units);
  return TEMP(e, STRING, index);
}

/* Forward declarations for lowering helpers referenced before definition. */
static uint32_t branch_select(Emit *e, uint32_t condition);

/* Blocks and labels, mirroring the Lua lowering. */

static int enter_block(Emit *e) {
  if (e->blocks == e->block_capacity) {
    e->block_capacity = e->block_capacity ? e->block_capacity * 2 : 16;
    e->parents =
        resize_array(e->parents, (size_t)e->block_capacity, sizeof *e->parents);
  }
  int previous = e->block;
  e->parents[e->blocks] = previous;
  e->block = e->blocks++;
  return previous;
}

static int block_visible(Emit *e, int label_block, int from) {
  for (int block = from; block >= 0; block = e->parents[block]) {
    if (block == label_block) {
      return 1;
    }
  }
  return 0;
}

static void resolve_gotos(Emit *e) {
  for (CLabelNode *g = e->gotos; g; g = g->next) {
    CLabelNode *target = NULL;
    for (CLabelNode *l = e->labels; l; l = l->next) {
      if (!strcmp(l->name, g->name) && block_visible(e, l->block, g->block)) {
        target = l;
        break;
      }
    }
    if (!target) {
      c99_error(e->m->c, 0, e->m->module->path, "no visible label '%s' for goto",
                g->name);
    }
    patch(e, g->at, 0, target->at);
  }
}

/* Canonical integer normalization on tagged doubles. */

static uint32_t const32(Emit *e, double value) {
  return number(e, value);
}

static uint32_t float_round(Emit *e, uint32_t v) {
  /* C component narrowing is a typed conversion, not a boxed Math call. */
  uint32_t value = TEMP(e, TYPED_UNBOX, ZX01_F64, v);
  uint32_t narrowed = TEMP(e, TYPED_CONVERT, 8, ZX01_F64, ZX01_F32, value);
  return TEMP(e, TYPED_CONVERT, 7, ZX01_F32, ZX01_F64, narrowed);
}

/* Static layout: one area per unit holding statics and string literals with
 * C alignment. */

static CStatic *static_intern_string(CModule *m, CExpr *literal) {
  const char *text = literal->text;
  size_t length = literal->length, align = c99_width(literal->type->base);
  for (CStatic *s = m->statics; s; s = s->next) {
    if (!s->var && s->unit == align && s->length == length &&
        !memcmp(s->text, text, length)) {
      return s;
    }
  }
  CStatic *s = source_alloc(&m->frontend->arena, sizeof *s);
  s->text = text;
  s->length = length;
  s->unit = align;
  s->offset = (m->static_bytes + align - 1) / align * align;
  m->static_bytes = s->offset + length + align; /* trailing NUL */
  if (m->statics_tail) {
    m->statics_tail->next = s;
  } else {
    m->statics = s;
  }
  m->statics_tail = s;
  return s;
}

static size_t static_place_var(C99 *c, size_t bytes, CVar *var) {
  CType *element = var->type;
  while (element->kind == C_ARRAY) {
    element = element->base;
  }
  if (element->kind == C_RECORD && !element->record->complete) {
    c99_error(c, var->line, var->file, "object '%s' has incomplete type", var->name);
  }
  size_t size = c99_sizeof(c, var->type);
  size_t align = c99_align(var->type);
  size_t offset = (bytes + align - 1) / align * align;
  if (offset > INT_MAX || size > INT_MAX - offset) {
    c99_error(c, var->line, var->file,
              "static storage exceeds the portable address range");
  }
  var->slot = (int)offset;
  return offset + size;
}

static void static_register_var(CModule *m, CVar *var, CExpr *init) {
  for (CStatic *s = m->statics; s; s = s->next) {
    if (s->var == var) {
      s->init = init;
      return;
    }
  }
  if (var->slot < 0) {
    m->static_bytes = static_place_var(m->c, m->static_bytes, var);
  }
  CStatic *s = source_alloc(&m->frontend->arena, sizeof *s);
  s->var = var;
  s->init = init;
  s->offset = (size_t)var->slot;
  if (m->statics_tail) {
    m->statics_tail->next = s;
  } else {
    m->statics = s;
  }
  m->statics_tail = s;
}

/* Pre-scan static locals and string literals before lowering any body. */
static void prescan_expr(CModule *m, CExpr *e);

static void prescan_stmt(CModule *m, CStmt *s) {
  if (!s) {
    return;
  }
  switch (s->kind) {
  case CS_BLOCK:
    for (CStmt *n = s->list; n; n = n->next) {
      prescan_stmt(m, n);
    }
    break;
  case CS_DECL: {
    for (CStmt *n = s->list; n; n = n->next) {
      CVar *var = (CVar *)n->expr;
      if (var && var->storage == 1 && var->type->kind != C_FUNCTION) {
        static_register_var(m, var, var->init);
      }
      if (var) {
        prescan_expr(m, var->init);
      }
    }
    break;
  }
  case CS_EXPR:
  case CS_RETURN:
    prescan_expr(m, s->expr);
    break;
  case CS_IF:
  case CS_WHILE:
  case CS_DO:
  case CS_SWITCH:
    prescan_expr(m, s->expr);
    prescan_stmt(m, s->body);
    prescan_stmt(m, s->else_body);
    break;
  case CS_FOR:
    if (s->list) {
      prescan_stmt(m, s->list);
    }
    prescan_expr(m, s->expr);
    if (s->else_body) {
      prescan_expr(m, s->else_body->expr);
    }
    prescan_stmt(m, s->body);
    break;
  case CS_LABEL:
  case CS_CASE:
  case CS_DEFAULT:
    prescan_stmt(m, s->body);
    break;
  default:
    break;
  }
}

static void prescan_expr(CModule *m, CExpr *e) {
  if (!e) {
    return;
  }
  if (e->kind == CX_CALL && e->a && e->a->kind == CX_NAME) {
    /* The name is the direct callee. Its arguments can still take addresses. */
    for (CExpr *arg = e->args; arg; arg = arg->next) {
      prescan_expr(m, arg);
    }
    return;
  }
  if (e->kind == CX_NAME) {
    return;
  }
  switch (e->kind) {
  case CX_STRING:
    static_intern_string(m, e);
    return;
  case CX_INT:
  case CX_FLOAT:
  case CX_SIZEOF_TYPE:
  case CX_ALIGNOF_TYPE:
    return;
  case CX_COMPOUND:
    prescan_expr(m, e->b);
    return;
  case CX_INITIALIZER:
    for (CExpr *item = e->args; item; item = item->next) {
      prescan_expr(m, item);
    }
    return;
  case CX_DESIGNATED:
    prescan_expr(m, e->c);
    return;
  case CX_MEMBER:
    prescan_expr(m, e->a);
    return;
  default:
    prescan_expr(m, e->a);
    prescan_expr(m, e->b);
    prescan_expr(m, e->c);
    for (CExpr *arg = e->args; arg; arg = arg->next) {
      prescan_expr(m, arg);
    }
    return;
  }
}

static uint32_t expression(Emit *e, CExpr *expr);
static void statement(Emit *e, CStmt *stmt);

static uint32_t helper_call(Emit *e, int helper, uint32_t *args, size_t count) {
  uint32_t closure = TEMP(e, GLOBAL_GET, (uint32_t)e->m->module->index,
                          SLOT_HELPERS + (uint32_t)helper);
  CWords all = {0};
  uint32_t result = fresh(e);
  words_push(&all, result);
  words_push(&all, closure);
  for (size_t i = 0; i < count; i++) {
    words_push(&all, args[i]);
  }
  uint32_t at = emit_words(e, ZX_OP_CALL, all.data, all.count);
  (void)at;
  words_free(&all);
  return result;
}

static int function_pointer(CType *type);

/* Subscripts and -> can follow a pointer stored in another object. Array
 * decay changes the expression type, so consult the declared storage to
 * distinguish an inline array from a pointer that needs to be read. */

static int function_pointer(CType *type) {
  return type->kind == C_FUNCTION ||
         (type->kind == C_POINTER && type->base->kind == C_FUNCTION);
}

/* Complex values are immutable register pairs. Addressable objects store
 * the two components in the same layout as an array of two real values. */
static uint32_t complex_value(Emit *e, CType *type, uint32_t real, uint32_t imag) {
  if (type->kind == C_FLOAT_COMPLEX) {
    real = float_round(e, real);
    imag = float_round(e, imag);
  }
  uint32_t parts[] = {name_index(e, "real"), real, name_index(e, "imag"), imag};
  return temporary(e, ZX_OP_OBJECT, parts, 4);
}

static uint32_t component(Emit *e, uint32_t value, const char *key) {
  return TEMP(e, GET, value, TEMP(e, STRING, name_index(e, key)));
}

/* Bit-fields share a little-endian storage unit. Keep loads and read/modify/
 * writes here so assignments, increments and initializers obey one rule. */
static CMember *bit_member(CExpr *expr) {
  return expr->kind == CX_MEMBER && ((CMember *)expr->b)->bit_field ? (CMember *)expr->b
                                                                    : NULL;
}

static CType *bit_storage(CMember *member) {
  size_t bytes = c99_width(member->type);
  return c99_int_type(bytes == 1 ? C_UCHAR : bytes == 2 ? C_USHORT : C_UINT);
}

/* ---------- truth values, null pointers and pointer arithmetic ---------- */

/* Materializes NUMBER 1 or 0 from a boolean-valued register. Comparisons and
 * branches never rely on zx_truth for numbers, so NaN cannot leak a wrong
 * condition value into C code. */
static uint32_t branch_select(Emit *e, uint32_t condition) {
  uint32_t result = fresh(e);
  move(e, result, const32(e, 0.0));
  uint32_t at = EMIT(e, BRANCH, condition, 0);
  move(e, result, const32(e, 1.0));
  patch(e, at, 1, here(e));
  return result;
}

/* ---------- variables ---------- */

/* Aggregates and variables whose address is taken live in linear memory;
 * other scalars live in a register. */
static int variable_memory(CVar *var) {
  return var->type->kind == C_RECORD || var->type->kind == C_ARRAY ||
         var->address_taken;
}

static void link_data(C99 *c, CVar *var) {
  CVar *definition = var->defined ? var : NULL;
  for (SourceModule *module = c->frontend->modules; module; module = module->next) {
    C99 *unit = module->c99;
    if (!unit || unit == c) {
      continue;
    }
    for (CVar *other = unit->file_scope->vars; other; other = other->next) {
      if (other->storage != 2 || strcmp(other->name, var->name)) {
        continue;
      }
      if (!c99_compatible_type(var->type, other->type, 0)) {
        c99_error(c, var->line, var->file, "incompatible declaration of '%s' in %s",
                  var->name, module->path);
      }
      if (other->defined) {
        /* Header declarations such as errno share one tentative object. A
         * definition with an initializer always wins, independent of order. */
        if (definition && definition->init && other->init) {
          c99_error(c, other->line, other->file,
                    "multiple definitions of '%s' (also defined in %s)", var->name,
                    definition->unit->module->path);
        }
        if (!definition || other->init ||
            (!definition->init && module->index < definition->unit->module->index)) {
          definition = other;
        }
      }
      break;
    }
  }
  var->definition = definition;
}

static CFn *linked_function(C99 *c, const char *name, CType *type,
                            SourceModule **owner) {
  CFn *found = NULL;
  for (SourceModule *module = c->frontend->modules; module; module = module->next) {
    C99 *unit = module->c99;
    if (!unit) {
      continue;
    }
    for (CFn *fn = unit->functions; fn; fn = fn->next) {
      if (!fn->defined || fn->is_static || strcmp(fn->name, name)) {
        continue;
      }
      if (found) {
        c99_error(c, fn->line, fn->file,
                  "multiple definitions of '%s' (also defined in %s)", name,
                  found->file);
      }
      if (!c99_compatible_type(type, fn->type, 0)) {
        c99_error(c, fn->line, fn->file, "incompatible declaration of '%s' in %s", name,
                  c->module->path);
      }
      found = fn;
      if (owner) {
        *owner = module;
      }
    }
  }
  return found;
}

static uint32_t complex_binary(Emit *e, int op, uint32_t a, uint32_t b, CType *type) {
  uint32_t x = component(e, a, "real"), y = component(e, a, "imag");
  uint32_t u = component(e, b, "real"), v = component(e, b, "imag");
  uint32_t real, imag;
  if (op == C_TOK_EQUAL || op == C_TOK_NOT_EQUAL) {
    unsigned compare = op == C_TOK_EQUAL ? BIN_EQ : BIN_NE;
    real = branch_select(e, TEMP(e, BINARY, compare, x, u));
    imag = branch_select(e, TEMP(e, BINARY, compare, y, v));
    return TEMP(e, BINARY, op == C_TOK_EQUAL ? BIN_BAND : BIN_BOR, real, imag);
  }
  /* These components are C numbers. Use typed arithmetic rather than the
   * dynamic language operator/coercion path. */
  x = TEMP(e, TYPED_UNBOX, ZX01_F64, x);
  y = TEMP(e, TYPED_UNBOX, ZX01_F64, y);
  u = TEMP(e, TYPED_UNBOX, ZX01_F64, u);
  v = TEMP(e, TYPED_UNBOX, ZX01_F64, v);
  if (op == '+' || op == '-') {
    unsigned operation = op == '+' ? ZX01_ADD : ZX01_SUB;
    real = TEMP(e, TYPED, ZX01_F64, operation, x, u);
    imag = TEMP(e, TYPED, ZX01_F64, operation, y, v);
  } else if (op == '*' || op == '/') {
    if (op == '/') {
      v = TEMP(e, TYPED, ZX01_F64, ZX01_MUL, v, number(e, -1.0));
    }
    uint32_t xu = TEMP(e, TYPED, ZX01_F64, ZX01_MUL, x, u),
             yv = TEMP(e, TYPED, ZX01_F64, ZX01_MUL, y, v);
    uint32_t xv = TEMP(e, TYPED, ZX01_F64, ZX01_MUL, x, v),
             yu = TEMP(e, TYPED, ZX01_F64, ZX01_MUL, y, u);
    real = TEMP(e, TYPED, ZX01_F64, ZX01_SUB, xu, yv);
    imag = TEMP(e, TYPED, ZX01_F64, ZX01_ADD, xv, yu);
    if (op == '/') {
      uint32_t uu = TEMP(e, TYPED, ZX01_F64, ZX01_MUL, u, u),
               vv = TEMP(e, TYPED, ZX01_F64, ZX01_MUL, v, v);
      uint32_t norm = TEMP(e, TYPED, ZX01_F64, ZX01_ADD, uu, vv);
      real = TEMP(e, TYPED, ZX01_F64, ZX01_DIV, real, norm);
      imag = TEMP(e, TYPED, ZX01_F64, ZX01_DIV, imag, norm);
    }
  } else {
    c99_error(e->m->c, 0, e->m->module->path, "invalid complex operator");
  }
  return complex_value(e, type, real, imag);
}

/* A complex value incremented in its real part. */
static uint32_t complex_increment(Emit *e, uint32_t v, CType *type, int up) {
  uint32_t real = component(e, v, "real"), imag = component(e, v, "imag");
  real = TEMP(e, BINARY, up ? BIN_ADD : BIN_SUB, real, const32(e, 1));
  return complex_value(e, type, real, imag);
}

/* ---------- expressions ---------- */

/* Declared library functions lower to memory operations or ZX builtins;
 * unknown externals fail with a precise diagnostic. */
enum {
  SPECIAL_NONE = -1,
  SPECIAL_FABS,
  SPECIAL_FMOD,
  SPECIAL_MEMCPY,
  SPECIAL_MEMMOVE,
  SPECIAL_MEMSET,
  SPECIAL_STRLEN,
  SPECIAL_STRCMP,
  SPECIAL_STRNCMP,
  SPECIAL_ASSERT_FAIL,
  SPECIAL_MALLOC,
  SPECIAL_CALLOC,
  SPECIAL_REALLOC,
  SPECIAL_FREE,
  SPECIAL_ZX_PRINT,
  SPECIAL_ZX_SERVICE,
  SPECIAL_ZX_VALUE,
  SPECIAL_MATH
};

static int builtin_special(const char *name) {
  if (!strncmp(name, "__zxv_", 6)) {
    return SPECIAL_ZX_VALUE;
  }

  static const struct {
    const char *name;
    int special;
  } table[] = {{"fabs", SPECIAL_FABS},
               {"fmod", SPECIAL_FMOD},
               {"memcpy", SPECIAL_MEMCPY},
               {"memmove", SPECIAL_MEMMOVE},
               {"memset", SPECIAL_MEMSET},
               {"strlen", SPECIAL_STRLEN},
               {"strcmp", SPECIAL_STRCMP},
               {"strncmp", SPECIAL_STRNCMP},
               {"__c_malloc", SPECIAL_MALLOC},
               {"__c_calloc", SPECIAL_CALLOC},
               {"__c_realloc", SPECIAL_REALLOC},
               {"__c_free", SPECIAL_FREE},
               {"zx_print", SPECIAL_ZX_PRINT},
               {"zx_service", SPECIAL_ZX_SERVICE},
               {"__c_assert_fail", SPECIAL_ASSERT_FAIL}};

  for (size_t i = 0; i < sizeof table / sizeof *table; i++) {
    if (!strcmp(table[i].name, name)) {
      return table[i].special;
    }
  }
  return SPECIAL_NONE;
}

static int math_builtin(const char *name) {
  static const struct {
    const char *name;
    int id;
  } table[] = {{"floor", 5},
               {"ceil", 6},
               {"sin", ZX_BUILTIN_SIN},
               {"cos", ZX_BUILTIN_COS},
               {"tan", ZX_BUILTIN_TAN},
               {"asin", ZX_BUILTIN_ASIN},
               {"acos", ZX_BUILTIN_ACOS},
               {"atan", ZX_BUILTIN_ATAN},
               {"atan2", ZX_BUILTIN_ATAN2},
               {"pow", ZX_BUILTIN_POW},
               {"exp", ZX_BUILTIN_EXP},
               {"log", ZX_BUILTIN_LOG},
               {"log2", ZX_BUILTIN_LOG2},
               {"log10", ZX_BUILTIN_LOG10},
               {"trunc", 7},
               {"sqrt", 9},
               {"acosh", ZX_BUILTIN_ACOSH},
               {"asinh", ZX_BUILTIN_ASINH},
               {"atanh", ZX_BUILTIN_ATANH},
               {"sinh", ZX_BUILTIN_SINH},
               {"cosh", ZX_BUILTIN_COSH},
               {"tanh", ZX_BUILTIN_TANH},
               {"log1p", ZX_BUILTIN_LOG1P},
               {"expm1", ZX_BUILTIN_EXPM1},

               {"cbrt", ZX_BUILTIN_CBRT},
               {"hypot", ZX_BUILTIN_HYPOT}};

  for (size_t i = 0; i < sizeof table / sizeof *table; i++) {
    if (!strcmp(table[i].name, name)) {
      return table[i].id;
    }
  }
  return -1;
}

static uint32_t call_closure(Emit *e, uint32_t fn, const CWords *args) {
  CWords all = {0};
  uint32_t result = fresh(e);
  words_push(&all, result);
  words_push(&all, fn);
  for (size_t i = 0; i < args->count; i++) {
    words_push(&all, args->data[i]);
  }
  emit_words(e, ZX_OP_CALL, all.data, all.count);
  words_free(&all);
  return result;
}

static CExpr *argument_at(CExpr *args, size_t index) {
  CExpr *item = args;
  while (index-- && item) {
    item = item->next;
  }
  return item;
}

static size_t argument_count(CExpr *args) {
  size_t count = 0;
  for (CExpr *item = args; item; item = item->next) {
    count++;
  }
  return count;
}

/* A C function already lowers to a ZX closure. Only expose signatures that
 * take positional ZX arguments without C conversions or varargs. */
static uint32_t callback_value(Emit *e, CExpr *fn) {
  if (fn->kind != CX_NAME || !function_pointer(fn->type) ||
      ((CVar *)fn->cast)->type->kind != C_FUNCTION) {
    c99_error(e->m->c, fn->line, fn->file, "zxv_callback expects a function name");
  }
  CType *signature = fn->type->base;
  if (signature->variadic ||
      (signature->base->kind != C_VOID && signature->base->kind != C_VALUE &&
       signature->base->kind != C_DOUBLE)) {
    c99_error(e->m->c, fn->line, fn->file,
              "callback '%s' must be non-variadic and return void, double or zx_value",
              fn->text);
  }
  for (size_t i = 0; i < signature->param_count; i++) {
    CType *param = signature->params[i];
    if (param->kind != C_VALUE && param->kind != C_DOUBLE) {
      c99_error(e->m->c, fn->line, fn->file,
                "callback '%s' parameter %zu must be double or zx_value", fn->text,
                i + 1);
    }
  }
  return expression(e, fn);
}

/* Keep conversions local to <zx.h> calls. C assignments, other variadic
 * calls and the explicit <ziran_value.h> interface retain their types. */
static uint32_t linear_argument_value(Emit *e, CExpr *item);

static uint32_t value_argument(Emit *e, CExpr *item) {
  return linear_argument_value(e, item);
}

/* Neutral value machinery for compatibility modules: raw tables, packs,
   byte strings, metatable storage, tail requests and call inspection.
   Language behavior stays in the modules behind these engine primitives. */
static int value_machinery(const char *op, unsigned *id) {
  static const struct {
    const char *name;
    unsigned builtin;
  } entries[] = {{"table_new", ZX_BUILTIN_TABLE_NEW},
                 {"table_get", ZX_BUILTIN_TABLE_GET},
                 {"table_length", ZX_BUILTIN_TABLE_LENGTH},
                 {"table_set", ZX_BUILTIN_TABLE_SET},
                 {"table_meta", ZX_BUILTIN_TABLE_META},
                 {"table_set_meta", ZX_BUILTIN_TABLE_SET_META},
                 {"value_meta", ZX_BUILTIN_VALUE_META},
                 {"value_set_meta", ZX_BUILTIN_VALUE_SET_META},
                 {"same", ZX_BUILTIN_SAME_VALUE},
                 {"is_pack", ZX_BUILTIN_IS_PACK},
                 {"pack", ZX_BUILTIN_MAKE_PACK},
                 {"as_bytes", ZX_BUILTIN_AS_BYTES},
                 {"as_literal_bytes", ZX_BUILTIN_AS_LITERAL_BYTES},
                 {"as_text", ZX_BUILTIN_AS_TEXT},
                 {"bytes_of", ZX_BUILTIN_BYTES_OF},
                 {"tail_request", ZX_BUILTIN_TAIL_REQUEST},
                 {"invoke_values", ZX_BUILTIN_INVOKE_VALUES},
                 {"value_id", ZX_BUILTIN_VALUE_ID},
                 {"is_closure", ZX_BUILTIN_IS_CLOSURE},
                 {"call_receiver", ZX_BUILTIN_CALL_WITH_RECEIVER},
                 {"parameter_type", ZX_BUILTIN_PARAMETER_TYPE},
                 {"value_type", ZX_BUILTIN_VALUE_TYPE},
                 {"table_entry", ZX_BUILTIN_TABLE_ENTRY},
                 {"is_bytes", ZX_BUILTIN_IS_BYTES},
                 {"function_field", ZX_BUILTIN_FUNCTION_FIELD},
                 {"userdata_state", ZX_BUILTIN_USERDATA_STATE},
                 {"is_accessor", ZX_BUILTIN_IS_ACCESSOR},
                 {"sequence_length", ZX_BUILTIN_SEQUENCE_LENGTH},
                 {"userdata_class", ZX_BUILTIN_USERDATA_CLASS}};

  for (size_t i = 0; i < sizeof entries / sizeof *entries; i++) {
    if (!strcmp(op, entries[i].name)) {
      *id = entries[i].builtin;
      return 1;
    }
  }
  return 0;
}

/* These operations expose ZX values to portable C without a provider ABI.
 * The opcodes and builtins are shared by the native and browser runners. */
static uint32_t value_intrinsic(Emit *e, CExpr *expr, const char *name) {
  const char *op = name + 6;
  if (!strcmp(op, "export") || !strcmp(op, "types") || !strcmp(op, "type_source") ||
      !strcmp(op, "declared_public")) {
    if (!expr->integer || e->fn != e->m->c->initializer) {
      c99_error(e->m->c, expr->line, expr->file,
                "zxv_%s must be a direct statement in zx_module_init", op);
    }
    if (!strcmp(op, "export")) {
      uint32_t value = expression(e, expr->args->next);
      EMIT(e, GLOBAL_SET, (uint32_t)e->module->index, (uint32_t)expr->integer, value);
    }
    return undefined_value(e);
  }
  if (!strcmp(op, "callback")) {
    CExpr *label = expr->args;
    CExpr *fn = label ? label->next : NULL;
    if (!fn || fn->next || label->kind != CX_STRING) {
      c99_error(e->m->c, expr->line, expr->file,
                "zxv_callback expects a function name");
    }
    return callback_value(e, fn);
  }
  if (!strcmp(op, "box") || !strcmp(op, "join")) {
    CExpr *item = expr->args ? expr->args->next : NULL;
    int join = !strcmp(op, "join");
    if (!item || (!join && item->next)) {
      c99_error(e->m->c, expr->line, expr->file, "invalid argument count for '%s'", op);
    }
    if (!join) {
      return value_argument(e, item);
    }
    uint32_t result = TEMP(e, STRING, name_index(e, ""));
    for (; item; item = item->next) {
      result = TEMP(e, BINARY, BIN_ADD, result, value_argument(e, item));
    }
    return result;
  }
  if (expr->import) {
    if (!strcmp(op, "load")) {
      return undefined_value(e);
    }
    CExpr *key = expr->args->next;
    uint32_t id = string_index(e, key->text, key->length);
    ZxModule *module = &e->m->program->modules[expr->import->index];
    for (uint32_t i = 0; i < module->export_count; i++) {
      if (module->exports[i].name == id) {
        return TEMP(e, GLOBAL_GET, (uint32_t)expr->import->index,
                    module->exports[i].slot);
      }
    }
    c99_error(e->m->c, expr->line, expr->file, "module does not export '%.*s'",
              (int)key->length, key->text);
  }
  int items = !strcmp(op, "items");
  int automatic = items || !strcmp(op, "apply") || !strcmp(op, "props");
  int record = !strcmp(op, "record") || !strcmp(op, "props");
  int invoke = !strcmp(op, "invoke") || !strcmp(op, "apply");
  if (invoke || record || items || !strcmp(op, "list")) {
    CWords operands = {0};
    uint32_t result = fresh(e);
    words_push(&operands, result);
    CExpr *first = items && expr->args ? expr->args->next : expr->args;
    for (CExpr *item = first; item; item = item->next) {
      if (record) {
        if (item->kind != CX_STRING || !item->next) {
          c99_error(e->m->c, expr->line, expr->file,
                    "expected literal key and ZX value");
        }
        uint32_t key = automatic
                           ? frontend_string(e->frontend, item->text, item->length)
                           : string_index(e, item->text, item->length);
        words_push(&operands, key);
        item = item->next;
      }
      if (!automatic && item->type->kind != C_VALUE) {
        c99_error(e->m->c, item->line, item->file, "zxv_%s requires ZX values", op);
      }
      words_push(&operands, automatic ? value_argument(e, item) : expression(e, item));
    }
    emit_words(e,
               invoke   ? ZX_OP_CALL
               : record ? ZX_OP_OBJECT
                        : ZX_OP_ARRAY,
               operands.data, operands.count);
    words_free(&operands);
    return result;
  }

  static const struct {
    const char *name;
    size_t arity;
  } operations[] = {{"number", 1},
                    {"as_number", 1},
                    {"undefined", 0},
                    {"empty_string", 0},
                    {"literal_string", 1},
                    {"null", 0},
                    {"array", 0},
                    {"object", 0},
                    {"get", 2},
                    {"set", 3},
                    {"length", 1},
                    {"concat", 2},
                    {"equal", 2},
                    {"truth", 1},
                    {"boolean", 1},
                    {"is_number", 1},
                    {"is_string", 1},
                    {"is_array", 1},
                    {"char", 1},
                    {"char_code", 2},
                    {"protect", 1},
                    {"promise_info", 1},
                    {"promise_resolve", 1},
                    {"promise_all", 1},
                    {"regexp", 2},
                    {"new_map", 1},
                    {"new_set", 1},
                    {"error", 1},
                    {"type_error", 1},
                    {"range_error", 1},
                    {"task_promise", 0},
                    {"delay", 1},
                    {"async_get", 1},
                    {"async_run", 4},
                    {"promise_with_resolvers", 0},
                    {"define_property", 3},
                    {"delete_property", 2},
                    {"new_bytes", 1},
                    {"new_data_view", 1},
                    {"get_prototype", 1},
                    {"set_prototype", 2},
                    {"throw", 1},
                    {"print", 1},
                    {"call0", 1},
                    {"call1", 2},
                    {"call2", 3},
                    {"call3", 4},
                    {"typeof", 1},
                    {"to_string", 1},
                    {"keys", 1},
                    {"service", 1},
                    {"method0", 2},
                    {"method1", 3},
                    {"method2", 4},
                    {"method3", 5},
                    {"less_equal", 2},
                    {"bind", 2},
                    {"partial", 2},
                    {"value_service", 1},
                    {"native", 1},
                    {"json_parse_safe", 1},
                    {"json_stringify", 1},
                    {"call", 2},
                    {"now", 0},
                    {"random_id", 0},
                    {"c_stream", 2},
                    {"c_clock", 0},
                    {"c_terminate", 2},
                    {"c_environment", 1},
                    {"c_system", 1},
                    {"complex", 2},
                    {"imag", 1},
                    {"local_time", 1},
                    {"host_locale", 0},
                    {"ui_capabilities", 0},
                    {"viewport", 0},
                    {"bounds", 1},
                    {"focus", 1},
                    {"focus_caret", 2},
                    {"mapping", 2},
                    {"table_new", 2},
                    {"table_get", 2},
                    {"table_length", 1},
                    {"table_set", 3},
                    {"table_meta", 1},
                    {"table_set_meta", 2},
                    {"value_meta", 1},
                    {"value_set_meta", 2},
                    {"same", 2},
                    {"is_pack", 1},
                    {"pack", 1},
                    {"as_bytes", 1},
                    {"as_literal_bytes", 1},
                    {"as_text", 1},
                    {"bytes_of", 1},
                    {"tail_request", 2},
                    {"invoke_values", 2},
                    {"value_id", 1},
                    {"is_closure", 1},
                    {"call_receiver", 3},
                    {"parameter_type", 2},
                    {"value_type", 1},
                    {"table_entry", 2},
                    {"is_bytes", 1},
                    {"function_field", 2},
                    {"userdata_state", 1},
                    {"is_accessor", 1},
                    {"sequence_length", 1},
                    {"userdata_class", 1}};

  size_t expected = (size_t)-1;
  for (size_t i = 0; i < sizeof operations / sizeof *operations; i++) {
    if (!strcmp(op, operations[i].name)) {
      expected = operations[i].arity;
      break;
    }
  }
  int method = !strcmp(op, "method");
  unsigned builtin = 0;
  size_t count = argument_count(expr->args);
  if (method ? count < 2 : (expected == (size_t)-1 || count != expected)) {
    c99_error(e->m->c, expr->line, expr->file,
              "invalid ZX value operation '%s' or argument count", op);
  }
  /* These names are immediate string indices. Building a C pointer object
   * for the literal on every call would leave an unused allocation. */
  int service =
      !strcmp(op, "native") || !strcmp(op, "service") || !strcmp(op, "value_service");
  if (service || !strncmp(op, "method", 6)) {
    CExpr *name = argument_at(expr->args, service ? 0 : 1);
    if (name->kind != CX_STRING) {
      c99_error(e->m->c, expr->line, expr->file,
                "ZX native, service and method names require a string literal");
    }
    uint32_t index = string_index(e, name->text, name->length);
    if (service) {
      return !strcmp(op, "native")          ? TEMP(e, NATIVE, index)
             : !strcmp(op, "value_service") ? TEMP(e, VALUE_SERVICE, index)
                                            : TEMP(e, SERVICE, index);
    }
    CWords operands = {0};
    uint32_t result = fresh(e);
    words_push(&operands, result);
    words_push(&operands, expression(e, expr->args));
    words_push(&operands, index);
    for (CExpr *item = name->next; item; item = item->next) {
      words_push(&operands, method ? value_argument(e, item) : expression(e, item));
    }
    emit_words(e, ZX_OP_METHOD, operands.data, operands.count);
    words_free(&operands);
    return result;
  }
  CWords args = {0};
  for (CExpr *item = expr->args; item; item = item->next) {
    words_push(&args, expression(e, item));
  }
  uint32_t a = args.count ? args.data[0] : 0;
  uint32_t b = args.count > 1 ? args.data[1] : 0;
  uint32_t result = 0;
  if (!strcmp(op, "number")) {
    result = a;
  } else if (!strcmp(op, "as_number")) {
    result = TEMP(e, UNARY, UNARY_POS, a);
  } else if (!strcmp(op, "undefined")) {
    result = undefined_value(e);
  } else if (!strcmp(op, "literal_string")) {
    result = TEMP(e, GET, a, TEMP(e, STRING, name_index(e, "s")));
  } else if (!strcmp(op, "empty_string")) {
    result = TEMP(e, STRING, name_index(e, ""));
  } else if (!strcmp(op, "null")) {
    result = TEMP(e, NULL);
  } else if (!strcmp(op, "array")) {
    result = TEMP(e, ARRAY);
  } else if (!strcmp(op, "object")) {
    result = TEMP(e, OBJECT);
  } else if (!strcmp(op, "get")) {
    result = TEMP(e, GET, a, b);
  } else if (!strcmp(op, "set")) {
    EMIT(e, SET, a, b, args.data[2]);
    result = undefined_value(e);
  } else if (!strcmp(op, "length")) {
    uint32_t key = TEMP(e, STRING, name_index(e, "length"));
    result = TEMP(e, UNARY, UNARY_POS, TEMP(e, GET, a, key));
  } else if (!strcmp(op, "concat")) {
    result = TEMP(e, BINARY, BIN_ADD, a, b);
  } else if (!strcmp(op, "truth")) {
    result = branch_select(e, a);
  } else if (!strcmp(op, "equal") || !strcmp(op, "less_equal")) {
    unsigned operation = !strcmp(op, "equal") ? BIN_EQ : BIN_LE;
    result = branch_select(e, TEMP(e, BINARY, operation, a, b));
  } else if (!strcmp(op, "boolean")) {
    result = fresh(e);
    move(e, result, TEMP(e, BOOLEAN, 0));
    uint32_t done = EMIT(e, BRANCH, a, 0);
    move(e, result, TEMP(e, BOOLEAN, 1));
    patch(e, done, 1, here(e));
  } else if (!strcmp(op, "is_number") || !strcmp(op, "is_string")) {
    uint32_t kind = call_closure(e, TEMP(e, BUILTIN, 19), &args);
    uint32_t expected = TEMP(e, STRING, name_index(e, op + 3));
    result = branch_select(e, TEMP(e, BINARY, BIN_EQ, kind, expected));
  } else if (!strcmp(op, "to_string") || !strcmp(op, "keys")) {
    result = call_closure(e, TEMP(e, BUILTIN, !strcmp(op, "keys") ? 21 : 2), &args);
  } else if (!strcmp(op, "regexp") || !strcmp(op, "new_map") ||
             !strcmp(op, "new_set")) {
    int regex = !strcmp(op, "regexp");
    unsigned id = regex                    ? ZX_BUILTIN_REGEXP
                  : !strcmp(op, "new_map") ? ZX_BUILTIN_MAP
                                           : ZX_BUILTIN_SET;
    uint32_t constructor = TEMP(e, BUILTIN, id);
    uint32_t parameters = regex ? TEMP(e, ARRAY, a, b) : TEMP(e, ARRAY, a);
    uint32_t construct = TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_CONSTRUCT);
    result = TEMP(e, CALL, construct, constructor, parameters);
  } else if (!strcmp(op, "promise_resolve") || !strcmp(op, "promise_all") ||
             !strcmp(op, "error") || !strcmp(op, "type_error") ||
             !strcmp(op, "range_error")) {
    unsigned id = !strcmp(op, "promise_resolve") ? ZX_BUILTIN_PROMISE_RESOLVE
                  : !strcmp(op, "promise_all")   ? ZX_BUILTIN_PROMISE_ALL
                  : !strcmp(op, "type_error")    ? ZX_BUILTIN_TYPE_ERROR
                  : !strcmp(op, "range_error")   ? ZX_BUILTIN_RANGE_ERROR
                                                 : ZX_BUILTIN_ERROR;
    result = call_closure(e, TEMP(e, BUILTIN, id), &args);
  } else if (!strcmp(op, "protect") || !strcmp(op, "promise_info") ||
             !strcmp(op, "task_promise") || !strcmp(op, "promise_with_resolvers")) {
    unsigned id = !strcmp(op, "protect")        ? ZX_BUILTIN_PROTECT
                  : !strcmp(op, "promise_info") ? ZX_BUILTIN_PROMISE_INFO
                  : !strcmp(op, "task_promise") ? ZX_BUILTIN_TASK_PROMISE
                                                : ZX_BUILTIN_PROMISE_WITH_RESOLVERS;
    result = call_closure(e, TEMP(e, BUILTIN, id), &args);
  } else if (!strcmp(op, "mapping")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_MAPPING), &args);
  } else if (!strcmp(op, "delay")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_DELAY), &args);
  } else if (!strcmp(op, "async_get") || !strcmp(op, "async_run")) {
    unsigned id =
        !strcmp(op, "async_get") ? ZX_BUILTIN_ASYNC_GET : ZX_BUILTIN_ASYNC_RUN;
    result = call_closure(e, TEMP(e, BUILTIN, id), &args);
  } else if (!strcmp(op, "define_property")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_DEFINE), &args);
  } else if (!strcmp(op, "delete_property")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_DELETE), &args);
  } else if (!strcmp(op, "get_prototype")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_PROTOTYPE), &args);
  } else if (!strcmp(op, "set_prototype")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_SET_PROTOTYPE), &args);
  } else if (!strcmp(op, "new_bytes") || !strcmp(op, "new_data_view")) {
    uint32_t constructor = TEMP(e, BUILTIN, ZX_BUILTIN_NUMERIC_ARRAY);
    unsigned kind = !strcmp(op, "new_bytes") ? ZX_TA_U8 : ZX_TA_DATA_VIEW;
    result = TEMP(e, CALL, constructor, number(e, kind), number(e, ZX_TA_NEW), a);
  } else if (!strcmp(op, "partial")) {
    result = helper_call(e, HELPER_VALUE_PARTIAL, args.data, args.count);
  } else if (!strcmp(op, "bind")) {
    result = helper_call(e, HELPER_VALUE_BIND, args.data, args.count);
  } else if (!strcmp(op, "json_parse_safe") || !strcmp(op, "json_stringify")) {
    result = call_closure(e, TEMP(e, BUILTIN, !strcmp(op, "json_parse_safe") ? 17 : 16),
                          &args);
  } else if (!strcmp(op, "complex")) {
    result = complex_value(e, expr->type, a, b);
  } else if (!strcmp(op, "imag")) {
    result = component(e, a, "imag");
  } else if (!strcmp(op, "c_terminate") || !strcmp(op, "c_environment") ||
             !strcmp(op, "c_system")) {
    unsigned id = !strcmp(op, "c_terminate")     ? ZX_BUILTIN_C_TERMINATE
                  : !strcmp(op, "c_environment") ? ZX_BUILTIN_C_ENVIRONMENT
                                                 : ZX_BUILTIN_C_SYSTEM;
    result = call_closure(e, TEMP(e, BUILTIN, id), &args);
  } else if (!strcmp(op, "c_clock")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_C_CLOCK), &args);
  } else if (!strcmp(op, "c_stream")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_C_STREAM), &args);
  } else if (!strcmp(op, "random_id")) {
    result = call_closure(e, TEMP(e, BUILTIN, 26), &args);
  } else if (!strcmp(op, "now") || !strcmp(op, "local_time") ||
             !strcmp(op, "host_locale") || !strcmp(op, "ui_capabilities") ||
             !strcmp(op, "viewport") || !strcmp(op, "bounds") || !strcmp(op, "focus") ||
             !strcmp(op, "focus_caret")) {
    unsigned builtin = !strcmp(op, "host_locale")       ? ZX_BUILTIN_HOST_LOCALE
                       : !strcmp(op, "now")             ? 18
                       : !strcmp(op, "local_time")      ? 25
                       : !strcmp(op, "ui_capabilities") ? ZX_BUILTIN_UI_CAPABILITIES
                       : !strcmp(op, "viewport")        ? 27
                       : !strcmp(op, "bounds")          ? 28
                                                        : ZX_BUILTIN_FOCUS;
    result = call_closure(e, TEMP(e, BUILTIN, builtin), &args);
  } else if (!strcmp(op, "typeof")) {
    result = call_closure(e, TEMP(e, BUILTIN, 19), &args);
  } else if (!strcmp(op, "is_array")) {
    result = branch_select(e, call_closure(e, TEMP(e, BUILTIN, 20), &args));
  } else if (!strcmp(op, "char")) {
    result = call_closure(e, TEMP(e, BUILTIN, 22), &args);
  } else if (!strcmp(op, "char_code")) {
    result = fresh(e);
    EMIT(e, METHOD, result, a, name_index(e, "charCodeAt"), b);
  } else if (!strcmp(op, "throw")) {
    EMIT(e, THROW, a);
    result = undefined_value(e);
  } else if (!strcmp(op, "print")) {
    result = call_closure(e, TEMP(e, BUILTIN, 0), &args);
  } else if (!strcmp(op, "call")) {
    /* A dynamic call with the arguments array as the argument vector. */
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_INVOKE_VALUES), &args);
  } else if (value_machinery(op, &builtin)) {
    result = call_closure(e, TEMP(e, BUILTIN, builtin), &args);
  } else if (!strncmp(op, "call", 4) && strlen(op) == 5 && op[4] >= '0' &&
             op[4] <= '3') {
    CWords call_args = {.data = args.data + 1, .count = args.count - 1};
    result = call_closure(e, a, &call_args);
  } else {
    c99_error(e->m->c, expr->line, expr->file, "unknown ZX value operation '%s'", op);
  }
  words_free(&args);
  return result;
}

/* A condition consumes truth directly. Only a comparison used as a C value
 * must materialize a numeric 0 or 1. Floating conditions still compare with
 * zero explicitly because C treats NaN as true. */
static uint32_t typed_condition(Emit *e, CExpr *expr);

static uint32_t branch_condition(Emit *e, CExpr *expr) {
  return typed_condition(e, expr);
}

/* ---------- typed scalar lowering ---------- */

/* A C arithmetic value in a typed register. Integers narrower than a word
 * keep their canonical sign- or zero-extended value in an i32. */
static uint32_t typed_kind(CType *t) {
  switch (t->kind) {
  case C_LONG:
  case C_ULONG:
  case C_LLONG:
  case C_ULLONG:
    return ZX01_I64;
  case C_FLOAT:
    return ZX01_F32;
  case C_DOUBLE:
    return ZX01_F64;
  default:
    return ZX01_I32;
  }
}

static int typed_float(CType *t) {
  return t->kind == C_FLOAT || t->kind == C_DOUBLE;
}

static int typed_signed(CType *t) {
  return !t->is_unsigned && t->kind != C_BOOL;
}

static uint32_t typed_const(Emit *e, uint32_t type, uint64_t bits) {
  return TEMP(e, TYPED_CONST, type, (uint32_t)bits, (uint32_t)(bits >> 32));
}

static uint32_t typed_integer(Emit *e, CType *t, uint64_t bits) {
  size_t width = c99_width(t);
  if (t->kind == C_BOOL) {
    bits = bits != 0;
  } else if (width < 8) {
    uint64_t mask = (UINT64_C(1) << (width * 8)) - 1;
    bits &= mask;
    if (typed_signed(t) && ((bits >> (width * 8 - 1)) & 1)) {
      bits |= ~mask;
    }
    bits = (uint32_t)bits;
  }
  return typed_const(e, typed_kind(t), bits);
}

static uint32_t typed_number(Emit *e, CType *t, double value) {
  if (t->kind == C_FLOAT) {
    float f = (float)value;
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return typed_const(e, ZX01_F32, bits);
  }
  if (t->kind == C_DOUBLE) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    return typed_const(e, ZX01_F64, bits);
  }
  return typed_integer(e, t, (uint64_t)(int64_t)value);
}

static uint32_t typed_zero(Emit *e, CType *t) {
  return typed_const(e, typed_kind(t), 0);
}

static uint32_t typed_op(Emit *e, uint32_t type, uint32_t op, uint32_t a, uint32_t b) {
  return TEMP(e, TYPED, type, op, a, b);
}

static uint32_t typed_compare(Emit *e, uint32_t type, uint32_t predicate, uint32_t a,
                              uint32_t b) {
  return TEMP(e, TYPED_COMPARE, type, predicate, a, b);
}

static uint32_t typed_convert(Emit *e, uint32_t mode, uint32_t from, uint32_t to,
                              uint32_t v) {
  return TEMP(e, TYPED_CONVERT, mode, from, to, v);
}

/* A comparison or truth value as the C int 0 or 1. */
static uint32_t typed_truth(Emit *e, uint32_t condition) {
  return TEMP(e, TYPED_SELECT, condition, typed_const(e, ZX01_I32, 1),
              typed_const(e, ZX01_I32, 0));
}

static uint32_t typed_nonzero(Emit *e, uint32_t v, CType *t) {
  uint32_t type = typed_kind(t);
  return typed_compare(e, type, 1, v, typed_const(e, type, 0));
}

static uint32_t typed_narrow(Emit *e, uint32_t v, CType *to) {
  if (to->kind == C_BOOL) {
    return typed_truth(e,
                       typed_compare(e, ZX01_I32, 1, v, typed_const(e, ZX01_I32, 0)));
  }
  size_t width = c99_width(to);
  if (width >= 4) {
    return v;
  }
  uint32_t bits = (uint32_t)width * 8;
  if (to->is_unsigned) {
    return typed_op(e, ZX01_I32, ZX01_BAND, v,
                    typed_const(e, ZX01_I32, (UINT32_C(1) << bits) - 1));
  }
  uint32_t shift = typed_const(e, ZX01_I32, 32 - bits);
  return typed_op(e, ZX01_I32, ZX01_ASHR, typed_op(e, ZX01_I32, ZX01_SHL, v, shift),
                  shift);
}

/* C conversions between arithmetic types. Out-of-range floating conversions
 * trap where C leaves them undefined. */
static int linear_cast(Emit *e, uint32_t v, CType *from, CType *to, uint32_t *out);

static uint32_t typed_cast(Emit *e, uint32_t v, CType *from, CType *to) {
  uint32_t linear;
  if (linear_cast(e, v, from, to, &linear)) {
    return linear;
  }
  if (to->kind == C_BOOL) {
    return from->kind == C_BOOL ? v : typed_truth(e, typed_nonzero(e, v, from));
  }
  uint32_t source = typed_kind(from), target = typed_kind(to);
  if (typed_float(from)) {
    if (typed_float(to)) {
      return source == target
                 ? v
                 : typed_convert(e, target == ZX01_F64 ? 7 : 8, source, target, v);
    }
    if (target == ZX01_I64) {
      return typed_convert(e, to->is_unsigned ? 6 : 5, source, ZX01_I64, v);
    }
    int word = to->is_unsigned && c99_width(to) == 4;
    return typed_narrow(e, typed_convert(e, word ? 6 : 5, source, ZX01_I32, v), to);
  }
  if (typed_float(to)) {
    return typed_convert(e, typed_signed(from) ? 3 : 4, source, target, v);
  }
  if (target == ZX01_I64) {
    return source == ZX01_I64
               ? v
               : typed_convert(e, typed_signed(from) ? 1 : 2, ZX01_I32, ZX01_I64, v);
  }
  if (source == ZX01_I64) {
    return typed_narrow(e, typed_convert(e, 0, ZX01_I64, ZX01_I32, v), to);
  }
  if (c99_width(to) < c99_width(from) || to->is_unsigned != from->is_unsigned) {
    return typed_narrow(e, v, to);
  }
  return v;
}

static int typed_comparison(int op) {
  return op == C_TOK_EQUAL || op == C_TOK_NOT_EQUAL || op == '<' || op == '>' ||
         op == C_TOK_LESS_EQUAL || op == C_TOK_GREATER_EQUAL;
}

/* Operands already share the usual arithmetic type. A comparison yields a
 * bool register; every other operator yields a value of that type. */
static uint32_t typed_binary(Emit *e, int op, uint32_t a, uint32_t b, CType *type) {
  uint32_t kind = typed_kind(type);
  int floating = typed_float(type), u = type->is_unsigned;
  uint32_t code;
  switch (op) {
  case '+':
    code = ZX01_ADD;
    break;
  case '-':
    code = ZX01_SUB;
    break;
  case '*':
    code = ZX01_MUL;
    break;
  case '/':
    code = floating ? ZX01_DIV : u ? ZX01_UDIV : ZX01_SDIV;
    break;
  case '%':
    code = floating ? ZX01_FREM : u ? ZX01_UREM : ZX01_SREM;
    break;
  case '&':
    code = ZX01_BAND;
    break;
  case '|':
    code = ZX01_BOR;
    break;
  case '^':
    code = ZX01_XOR;
    break;
  case C_TOK_SHIFT_LEFT:
    code = ZX01_SHL;
    break;
  case C_TOK_SHIFT_RIGHT:
    code = u ? ZX01_LSHR : ZX01_ASHR;
    break;
  default: {
    uint32_t base = floating ? 10 : u ? 6 : 2;
    uint32_t predicate = op == C_TOK_EQUAL           ? 0
                         : op == C_TOK_NOT_EQUAL     ? 1
                         : op == '<'                 ? base
                         : op == C_TOK_LESS_EQUAL    ? base + 1
                         : op == '>'                 ? base + 2
                         : op == C_TOK_GREATER_EQUAL ? base + 3
                                                     : UINT32_MAX;
    if (predicate == UINT32_MAX) {
      c99_error(e->m->c, 0, e->m->module->path, "binary operator %d is not typed", op);
    }
    return typed_compare(e, kind, predicate, a, b);
  }
  }
  return typed_op(e, kind, code, a, b);
}

static uint32_t typed_increment(Emit *e, uint32_t v, CType *type, int up) {
  uint32_t kind = typed_kind(type);
  uint32_t one =
      typed_float(type) ? typed_number(e, type, 1.0) : typed_const(e, kind, 1);
  uint32_t value = typed_op(e, kind, up ? ZX01_ADD : ZX01_SUB, v, one);
  return kind == ZX01_I32 ? typed_narrow(e, value, type) : value;
}

static uint32_t typed_value(Emit *e, CExpr *expr);
static int linear_special(Emit *e, CExpr *x, uint32_t *out);
static int linear_dynamic(CType *t);
static int linear_pointer_operands(CExpr *x);
static uint32_t linear_compare(Emit *e, CExpr *x);
static uint32_t linear_dynamic_truth(Emit *e, uint32_t v);

static uint32_t typed_condition(Emit *e, CExpr *expr) {
  if (c99_is_complex(expr->type)) {
    uint32_t truth =
        typed_cast(e, typed_value(e, expr), expr->type, c99_int_type(C_BOOL));
    return typed_compare(e, ZX01_I32, 1, truth, typed_const(e, ZX01_I32, 0));
  }
  if (linear_dynamic(expr->type)) {
    uint32_t truth = linear_dynamic_truth(e, typed_value(e, expr));
    return typed_compare(e, ZX01_I32, 1, truth, typed_const(e, ZX01_I32, 0));
  }
  if (expr->kind == CX_BINARY && typed_comparison(expr->op) &&
      (c99_is_complex(expr->a->type) || c99_is_complex(expr->b->type))) {
    return typed_nonzero(e, typed_value(e, expr), expr->type);
  }
  if (expr->kind == CX_BINARY && typed_comparison(expr->op) &&
      linear_pointer_operands(expr)) {
    return linear_compare(e, expr);
  }
  if (expr->kind == CX_BINARY && typed_comparison(expr->op)) {
    uint32_t a = typed_value(e, expr->a);
    uint32_t b = typed_value(e, expr->b);
    return typed_binary(e, expr->op, a, b, expr->a->type);
  }
  return typed_nonzero(e, typed_value(e, expr), expr->type);
}

static uint32_t typed_value(Emit *e, CExpr *expr) {
  uint32_t linear;
  if (linear_special(e, expr, &linear)) {
    return linear;
  }
  switch (expr->kind) {
  case CX_INT:
    return typed_integer(e, expr->type, expr->integer);
  case CX_FLOAT:
    return typed_number(e, expr->type, expr->number);
  case CX_NAME:
    return typed_integer(e, expr->type, (uint64_t)((CVar *)expr->cast)->enum_value);
  case CX_UNARY: {
    if (expr->op == '!') {
      return typed_truth(e, typed_compare(e, typed_kind(expr->a->type), 0,
                                          typed_value(e, expr->a),
                                          typed_zero(e, expr->a->type)));
    }
    uint32_t v = typed_cast(e, typed_value(e, expr->a), expr->a->type, expr->type);
    uint32_t kind = typed_kind(expr->type);
    if (expr->op == '-') {
      return typed_op(e, kind, ZX01_NEG, v, v);
    }
    if (expr->op == '~') {
      uint32_t ones = typed_const(e, kind, kind == ZX01_I64 ? UINT64_MAX : UINT32_MAX);
      return typed_narrow(e, typed_op(e, kind, ZX01_XOR, v, ones), expr->type);
    }
    return v;
  }
  case CX_BINARY: {
    uint32_t a = typed_value(e, expr->a);
    uint32_t b = typed_value(e, expr->b);
    if (typed_comparison(expr->op)) {
      return typed_truth(e, typed_binary(e, expr->op, a, b, expr->a->type));
    }
    if (expr->op == C_TOK_SHIFT_LEFT || expr->op == C_TOK_SHIFT_RIGHT) {
      b = typed_cast(e, b, expr->b->type, expr->a->type);
    }
    return typed_binary(e, expr->op, a, b, expr->type);
  }
  case CX_LOGICAL: {
    int is_and = expr->op == C_TOK_LOGICAL_AND;
    uint32_t result = fresh(e);
    move(e, result, typed_const(e, ZX01_I32, is_and ? 0 : 1));
    uint32_t left = typed_condition(e, expr->a);
    uint32_t left_decides = EMIT(e, BRANCH, left, 0);
    uint32_t done = 0;
    if (!is_and) {
      done = jump(e);
      patch(e, left_decides, 1, here(e));
    }
    move(e, result, typed_truth(e, typed_condition(e, expr->b)));
    if (is_and) {
      patch(e, left_decides, 1, here(e));
    } else {
      patch(e, done, 0, here(e));
    }
    return result;
  }
  case CX_CONDITIONAL: {
    uint32_t condition = typed_condition(e, expr->a);
    uint32_t result = fresh(e);
    uint32_t skip_then = EMIT(e, BRANCH, condition, 0);
    if (expr->type->kind == C_VOID) {
      typed_value(e, expr->b);
      uint32_t done = jump(e);
      patch(e, skip_then, 1, here(e));
      typed_value(e, expr->c);
      patch(e, done, 0, here(e));
      return result;
    }
    move(e, result, typed_value(e, expr->b));
    uint32_t done = jump(e);
    patch(e, skip_then, 1, here(e));
    move(e, result, typed_value(e, expr->c));
    patch(e, done, 0, here(e));
    return result;
  }
  case CX_CAST:
    if (expr->cast->kind == C_VOID) {
      typed_value(e, expr->a);
      return undefined_value(e);
    }
    return typed_cast(e, typed_value(e, expr->a), expr->a->type, expr->cast);
  case CX_COMMA:
    typed_value(e, expr->a);
    return typed_value(e, expr->b);
  default:
    c99_error(e->m->c, expr->line, expr->file, "internal: untyped expression kind %d",
              expr->kind);
  }
}

/* ---------- linear C memory ---------- */

/* In linear mode every C function has a typed body over the runtime's linear
   memory. A pointer is an i32 byte offset and an aggregate value is the
   address of its first byte. Only zx_value and function values stay
   dynamic; a null function pointer is the Number 0. */

static uint32_t linear_value(Emit *e, CExpr *x);
static uint32_t linear_address(Emit *e, CExpr *x);
static void linear_init(Emit *e, uint32_t base, CType *type, CExpr *init);
static void normal_termination(Emit *e);
static void clear_above(Emit *e, uint32_t watermark);
static void emit_unwind(Emit *e);

static _Noreturn void linear_unsupported(Emit *e, CExpr *x, const char *what) {
  c99_error(e->m->c, x ? x->line : e->line, x ? x->file : e->m->module->path,
            "%s is not supported in linear C memory yet", what);
}

static int linear_dynamic(CType *t) {
  return t->kind == C_VALUE || function_pointer(t);
}

static int linear_aggregate(CType *t) {
  return t->kind == C_RECORD || t->kind == C_ARRAY;
}

static int linear_address_type(CType *t) {
  return (t->kind == C_POINTER && !function_pointer(t)) || linear_aggregate(t);
}

static CType *linear_word(void) {
  return c99_int_type(C_UINT);
}

/* A complex value is an immutable {real, imag} object, as in scalar code. */
static uint32_t linear_kind(Emit *e, CType *t) {
  (void)e;
  if (linear_dynamic(t) || c99_is_complex(t)) {
    return ZX01_DYN;
  }
  return linear_address_type(t) ? ZX01_I32 : typed_kind(t);
}

static uint32_t linear_word_const(Emit *e, uint32_t value) {
  return typed_const(e, ZX01_I32, value);
}

static uint32_t linear_offset(Emit *e, uint32_t address, size_t offset) {
  return offset ? typed_op(e, ZX01_I32, ZX01_ADD, address,
                           linear_word_const(e, (uint32_t)offset))
                : address;
}

static uint32_t linear_memory(Emit *e, unsigned op, uint32_t a, uint32_t b,
                              uint32_t c) {
  return TEMP(e, TYPED_MEMORY, op, a, b, c);
}

static uint32_t linear_zero(Emit *e, CType *t) {
  if (linear_dynamic(t)) {
    return number(e, 0.0);
  }
  if (c99_is_complex(t)) {
    return complex_value(e, t, number(e, 0.0), number(e, 0.0));
  }
  return typed_zero(e, linear_address_type(t) ? linear_word() : t);
}

/* Automatic objects in memory live in the function's shadow stack frame. */
static uint32_t linear_frame(Emit *e, CType *type) {
  if (!e->frame_reg) {
    linear_unsupported(e, NULL, "an object with automatic storage here");
  }
  size_t bytes = c99_sizeof(e->m->c, type), align = c99_align(type);
  if (align > 16) {
    align = 16;
  }
  size_t offset = (e->frame_bytes + align - 1) / align * align;
  e->frame_bytes = offset + (bytes ? bytes : 1);
  return linear_offset(e, e->frame_reg, offset);
}

/* Another unit's static area exists once its initializer has run. */
static uint32_t linear_unit_base(Emit *e, C99 *unit) {
  if (!unit || unit == e->m->c) {
    e->static_used = 1;
    return e->static_reg;
  }
  return TEMP(e, DIRECT, unit->function_base + unit->function_count + 1);
}

static uint32_t linear_static(Emit *e, CVar *var) {
  CVar *def = var->definition ? var->definition : var;
  if (def->slot < 0) {
    c99_error(e->m->c, var->line, var->file,
              "undefined reference to data symbol '%s' in portable ZX image",
              var->name);
  }
  return linear_offset(e, linear_unit_base(e, def->unit), (size_t)def->slot);
}

static uint32_t linear_load_kind(Emit *e, CType *t) {
  if (linear_dynamic(t)) {
    return ZX_LOAD_VALUE;
  }
  if (c99_is_complex(t)) {
    linear_unsupported(e, NULL, "a complex value");
  }
  if (t->kind == C_POINTER) {
    return ZX_LOAD_POINTER;
  }
  if (t->kind == C_FLOAT || t->kind == C_DOUBLE) {
    return t->kind == C_FLOAT ? ZX_LOAD_F32 : ZX_LOAD_F64;
  }
  size_t width = c99_width(t);
  int u = t->is_unsigned || t->kind == C_BOOL;
  return width == 1   ? (u ? ZX_LOAD_U8 : ZX_LOAD_S8)
         : width == 2 ? (u ? ZX_LOAD_U16 : ZX_LOAD_S16)
         : width == 8 ? ZX_LOAD_I64
                      : ZX_LOAD_I32;
}

static uint32_t linear_store_kind(Emit *e, CType *t) {
  if (linear_dynamic(t)) {
    return ZX_STORE_VALUE;
  }
  if (c99_is_complex(t)) {
    linear_unsupported(e, NULL, "a complex value");
  }
  if (t->kind == C_POINTER) {
    return ZX_STORE_POINTER;
  }
  if (t->kind == C_FLOAT || t->kind == C_DOUBLE) {
    return t->kind == C_FLOAT ? ZX_STORE_F32 : ZX_STORE_F64;
  }
  size_t width = c99_width(t);
  return width == 1   ? ZX_STORE_I8
         : width == 2 ? ZX_STORE_I16
         : width == 8 ? ZX_STORE_I64
                      : ZX_STORE_I32;
}

/* The real and imaginary parts as f64 from a complex value. */
static uint32_t linear_part(Emit *e, uint32_t v, const char *key) {
  return TEMP(e, TYPED_UNBOX, ZX01_F64, component(e, v, key));
}

static uint32_t linear_load(Emit *e, uint32_t address, CType *t) {
  if (linear_aggregate(t)) {
    return address;
  }
  if (c99_is_complex(t)) {
    CType *part = c99_int_type(t->kind == C_FLOAT_COMPLEX ? C_FLOAT : C_DOUBLE);
    CType *real = c99_int_type(C_DOUBLE);
    size_t width = c99_width(part);
    uint32_t x = TEMP(e, TYPED_LOAD, linear_load_kind(e, part), address);
    uint32_t y = TEMP(e, TYPED_LOAD, linear_load_kind(e, part),
                      linear_offset(e, address, width));
    return complex_value(e, t, typed_cast(e, x, part, real),
                         typed_cast(e, y, part, real));
  }
  if (t->kind == C_FUNCTION || t->kind == C_VOID) {
    linear_unsupported(e, NULL, "loading a function or void object");
  }
  return TEMP(e, TYPED_LOAD, linear_load_kind(e, t), address);
}

/* Dynamic values carry their side-table entries to the destination. */
static void linear_copy(Emit *e, uint32_t to, uint32_t from, size_t bytes) {
  uint32_t size = linear_word_const(e, (uint32_t)bytes);
  linear_memory(e, ZX_MEMORY_COPY, to, from, size);
}

static void linear_store(Emit *e, uint32_t address, uint32_t v, CType *t) {
  if (c99_is_complex(t)) {
    CType *part = c99_int_type(t->kind == C_FLOAT_COMPLEX ? C_FLOAT : C_DOUBLE);
    CType *real = c99_int_type(C_DOUBLE);
    uint32_t x = typed_cast(e, linear_part(e, v, "real"), real, part);
    uint32_t y = typed_cast(e, linear_part(e, v, "imag"), real, part);
    EMIT(e, TYPED_STORE, linear_store_kind(e, part), address, x);
    EMIT(e, TYPED_STORE, linear_store_kind(e, part),
         linear_offset(e, address, c99_width(part)), y);
    return;
  }
  if (t->kind == C_RECORD) {
    linear_copy(e, address, v, c99_sizeof(e->m->c, t));
    return;
  }
  if (t->kind == C_ARRAY) {
    c99_error(e->m->c, 0, e->m->module->path, "arrays are not assignable");
  }
  EMIT(e, TYPED_STORE, linear_store_kind(e, t), address, v);
}

/* An int 0 or 1 from the truth of a dynamic value. */
static uint32_t linear_dynamic_truth(Emit *e, uint32_t v) {
  uint32_t result = fresh(e);
  move(e, result, linear_word_const(e, 0));
  uint32_t at = EMIT(e, BRANCH, v, 0);
  move(e, result, linear_word_const(e, 1));
  patch(e, at, 1, here(e));
  return result;
}

/* Conversions involving addresses and dynamic values. Arithmetic
   conversions return 0 and use the scalar rules. */
static int linear_cast(Emit *e, uint32_t v, CType *from, CType *to, uint32_t *out) {
  if (to->kind == C_VOID) {
    *out = v;
    return 1;
  }
  if (c99_is_complex(from) || c99_is_complex(to)) {
    CType *real = c99_int_type(C_DOUBLE);
    if (!c99_is_complex(from)) {
      uint32_t x = typed_cast(e, v, from, real);
      *out = complex_value(e, to, x, number(e, 0.0));
    } else if (!c99_is_complex(to)) {
      uint32_t x = linear_part(e, v, "real");
      if (to->kind == C_BOOL) {
        uint32_t y = linear_part(e, v, "imag");
        uint32_t zero = typed_const(e, ZX01_F64, 0);
        uint32_t either =
            typed_op(e, ZX01_I32, ZX01_BOR,
                     typed_truth(e, typed_compare(e, ZX01_F64, 1, x, zero)),
                     typed_truth(e, typed_compare(e, ZX01_F64, 1, y, zero)));
        *out = either;
      } else {
        *out = typed_cast(e, x, real, to);
      }
    } else {
      *out = from->kind == to->kind ? v
                                    : complex_value(e, to, linear_part(e, v, "real"),
                                                    linear_part(e, v, "imag"));
    }
    return 1;
  }
  int fd = linear_dynamic(from), td = linear_dynamic(to);
  if (fd || td) {
    if (fd && td) {
      *out = v;
    } else if (td) {
      *out = number(e, 0.0);
    } else if (to->kind == C_BOOL) {
      *out = linear_dynamic_truth(e, v);
    } else {
      linear_unsupported(e, NULL, "converting a function or zx_value to an object");
    }
    return 1;
  }
  int fa = linear_address_type(from), ta = linear_address_type(to);
  if (!fa && !ta) {
    return 0;
  }
  if (fa && ta) {
    *out = v;
  } else if (fa) {
    *out = typed_cast(e, v, linear_word(), to);
  } else {
    *out = typed_cast(e, v, from, linear_word());
  }
  return 1;
}

/* A C value as a dynamic operand: numbers and addresses become f64. */
static uint32_t linear_box(Emit *e, uint32_t v, CType *t) {
  if (t->kind == C_VOID || linear_dynamic(t) || c99_is_complex(t)) {
    return v;
  }
  CType *source = linear_address_type(t) ? linear_word() : t;
  return typed_cast(e, v, source, c99_int_type(C_DOUBLE));
}

static uint32_t linear_unbox(Emit *e, uint32_t v, CType *t) {
  if (t->kind == C_VOID || linear_dynamic(t) || c99_is_complex(t)) {
    return v;
  }
  uint32_t real = TEMP(e, TYPED_UNBOX, ZX01_F64, v);
  CType *target = linear_address_type(t) ? linear_word() : t;
  return typed_cast(e, real, c99_int_type(C_DOUBLE), target);
}

/* Dynamic calls pass 64-bit integers as {lo, hi} words, as declared. */
static uint32_t linear_abi_box(Emit *e, uint32_t v, CType *t) {
  if (!c99_is_wide_integer(t)) {
    return linear_box(e, v, t);
  }
  CType *real = c99_int_type(C_DOUBLE);
  uint32_t shift = typed_const(e, ZX01_I64, 32);
  uint32_t lo = typed_convert(e, 0, ZX01_I64, ZX01_I32, v);
  uint32_t hi = typed_convert(e, 0, ZX01_I64, ZX01_I32,
                              typed_op(e, ZX01_I64, ZX01_LSHR, v, shift));
  uint32_t parts[] = {name_index(e, "lo"), typed_cast(e, lo, linear_word(), real),
                      name_index(e, "hi"), typed_cast(e, hi, linear_word(), real)};
  return temporary(e, ZX_OP_OBJECT, parts, 4);
}

static uint32_t linear_abi_unbox(Emit *e, uint32_t v, CType *t) {
  if (!c99_is_wide_integer(t)) {
    return linear_unbox(e, v, t);
  }
  CType *real = c99_int_type(C_DOUBLE), *word = c99_int_type(C_ULLONG);
  uint32_t lo =
      typed_cast(e, TEMP(e, TYPED_UNBOX, ZX01_F64, component(e, v, "lo")), real, word);
  uint32_t hi =
      typed_cast(e, TEMP(e, TYPED_UNBOX, ZX01_F64, component(e, v, "hi")), real, word);
  uint32_t shift = typed_const(e, ZX01_I64, 32);
  return typed_op(e, ZX01_I64, ZX01_BOR, lo,
                  typed_op(e, ZX01_I64, ZX01_SHL, hi, shift));
}

static uint32_t linear_text(Emit *e, CExpr *arg) {
  size_t length;
  const char *text = constant_ascii(arg, &length);
  if (text) {
    return TEMP(e, STRING, frontend_string(e->frontend, text, length));
  }
  uint32_t address = linear_value(e, arg);
  return linear_memory(e, ZX_MEMORY_TEXT, address, address, address);
}

/* A <zx.h> argument converted by its C type. */
static uint32_t linear_argument_value(Emit *e, CExpr *item) {
  CType *type = item->type;
  if (type->kind == C_VALUE) {
    return linear_value(e, item);
  }
  if (c99_is_arithmetic(type) && !c99_is_complex(type)) {
    return linear_box(e, linear_value(e, item), type);
  }
  if (function_pointer(type)) {
    return callback_value(e, item);
  }
  if (type->kind == C_POINTER && type->base->kind == C_CHAR) {
    return linear_text(e, item);
  }
  c99_error(e->m->c, item->line, item->file,
            "expected a ZX value, number, UTF-8 string or callback function");
}

static uint32_t linear_function(Emit *e, CVar *var) {
  CFn *fn = var->function;
  SourceModule *owner = e->m->module;
  if (!fn && var->storage != 1) {
    fn = linked_function(e->m->c, var->name, var->type, &owner);
  }
  if (!fn) {
    c99_error(e->m->c, 0, e->m->module->path,
              "undefined reference to '%s' in portable ZX image", var->name);
  }
  if (owner != e->m->module) {
    linear_unit_base(e, owner->c99);
  }
  return TEMP(e, GLOBAL_GET, (uint32_t)owner->index, (uint32_t)fn->slot);
}

/* A static scalar whose address is never taken lives in a typed module
   slot instead of memory, so native code can keep it in a register. */
static int linear_promotable(CVar *var) {
  CType *t = var->type;
  return var->storage == 1 && !var->address_taken &&
         !(t->qualifiers & C_QUAL_VOLATILE) &&
         (!var->definition || var->definition == var) &&
         (c99_is_arithmetic(t) || t->kind == C_POINTER || t->kind == C_ENUM ||
          t->kind == C_VALUE) &&
         !c99_is_complex(t);
}

static uint32_t linear_slot(CVar *var) {
  CVar *def = var->definition ? var->definition : var;
  return def->storage == 1 ? def->pointer_slot : 0;
}

static uint32_t linear_variable(Emit *e, CVar *var) {
  if (var->storage == 0) {
    return var->reg;
  }
  if (var->storage == 1 || var->storage == 2) {
    return linear_static(e, var);
  }
  c99_error(e->m->c, var->line, var->file, "'%s' has no storage", var->name);
}

/* Bit-fields share a little-endian storage unit. */
static uint32_t linear_bits(Emit *e, uint32_t bits, CMember *member) {
  unsigned width = member->bit_width;
  if (width < 32) {
    bits = typed_op(e, ZX01_I32, ZX01_BAND, bits,
                    linear_word_const(e, UINT32_MAX >> (32 - width)));
    if (typed_signed(member->type)) {
      uint32_t shift = linear_word_const(e, 32 - width);
      bits = typed_op(e, ZX01_I32, ZX01_ASHR,
                      typed_op(e, ZX01_I32, ZX01_SHL, bits, shift), shift);
    }
  }
  CType *source = typed_signed(member->type) ? c99_int_type(C_INT) : linear_word();
  return typed_cast(e, bits, source, member->type);
}

static uint32_t linear_bit_load(Emit *e, uint32_t address, CMember *member) {
  uint32_t raw = linear_load(e, address, bit_storage(member));
  uint32_t shift = linear_word_const(e, member->bit_offset);
  return linear_bits(e, typed_op(e, ZX01_I32, ZX01_LSHR, raw, shift), member);
}

static uint32_t linear_bit_store(Emit *e, uint32_t address, uint32_t value,
                                 CMember *member) {
  CType *storage = bit_storage(member);
  uint32_t bits = typed_cast(e, value, member->type, linear_word());
  uint32_t mask = (UINT32_MAX >> (32 - member->bit_width)) << member->bit_offset;
  uint32_t old = typed_op(e, ZX01_I32, ZX01_BAND, linear_load(e, address, storage),
                          linear_word_const(e, ~mask));
  uint32_t shifted =
      typed_op(e, ZX01_I32, ZX01_SHL, bits, linear_word_const(e, member->bit_offset));
  shifted = typed_op(e, ZX01_I32, ZX01_BAND, shifted, linear_word_const(e, mask));
  linear_store(e, address, typed_op(e, ZX01_I32, ZX01_BOR, old, shifted), storage);
  return linear_bits(e, bits, member);
}

static uint32_t linear_scale(Emit *e, uint32_t index, CType *from, size_t stride) {
  index = typed_cast(e, index, from, linear_word());
  return stride == 1 ? index
                     : typed_op(e, ZX01_I32, ZX01_MUL, index,
                                linear_word_const(e, (uint32_t)stride));
}

static size_t linear_stride(Emit *e, CType *pointer) {
  size_t stride = c99_sizeof(e->m->c, pointer->base);
  return stride ? stride : 1;
}

/* Array decay changes an expression's type. The object itself has the
   declared member type or the element type of the indexed operand. */
static CExpr *linear_indexed(CExpr *x, CExpr **index) {
  int swap = !linear_address_type(x->a->type);
  *index = swap ? x->a : x->b;
  return swap ? x->b : x->a;
}

static CType *linear_object(CExpr *x) {
  CExpr *index;
  switch (x->kind) {
  case CX_MEMBER:
    return ((CMember *)x->b)->type;
  case CX_INDEX:
    return linear_indexed(x, &index)->type->base;
  case CX_UNARY:
    return x->op == '*' &&
                   (x->a->type->kind == C_POINTER || x->a->type->kind == C_ARRAY)
               ? x->a->type->base
               : x->type;
  default:
    return x->type;
  }
}

static uint32_t linear_address(Emit *e, CExpr *x) {
  switch (x->kind) {
  case CX_NAME: {
    CVar *var = (CVar *)x->cast;
    if (var->type->kind == C_FUNCTION) {
      break;
    }
    if (var->storage == 0 && !variable_memory(var)) {
      break;
    }
    return linear_variable(e, var);
  }
  case CX_STRING:
    return linear_value(e, x);
  case CX_UNARY:
    if (x->op != '*') {
      break;
    }
    return linear_value(e, x->a);
  case CX_INDEX: {
    CExpr *index, *pointer = linear_indexed(x, &index);
    uint32_t base = linear_value(e, pointer);
    uint32_t delta = linear_value(e, index);
    return typed_op(
        e, ZX01_I32, ZX01_ADD, base,
        linear_scale(e, delta, index->type, linear_stride(e, pointer->type)));
  }
  case CX_MEMBER: {
    CMember *member = (CMember *)x->b;
    return linear_offset(e, linear_value(e, x->a), member->offset);
  }
  case CX_COMPOUND: {
    uint32_t address = linear_frame(e, x->cast);
    uint32_t zero = linear_word_const(e, 0);
    uint32_t size = linear_word_const(e, (uint32_t)c99_sizeof(e->m->c, x->cast));
    linear_memory(e, ZX_MEMORY_FILL, address, zero, size);
    linear_init(e, address, x->cast, x->b);
    return address;
  }
  default:
    if (linear_aggregate(x->type)) {
      return linear_value(e, x);
    }
    break;
  }
  c99_error(e->m->c, x->line, x->file, "expression has no address in linear C memory");
}

/* Pointer and function comparisons as a bool register. */
static uint32_t linear_compare(Emit *e, CExpr *x) {
  if (linear_dynamic(x->a->type) || linear_dynamic(x->b->type)) {
    if (x->op != C_TOK_EQUAL && x->op != C_TOK_NOT_EQUAL) {
      linear_unsupported(e, x, "ordering function pointers");
    }
    uint32_t a = linear_value(e, x->a), b = linear_value(e, x->b);
    a = linear_dynamic(x->a->type) ? a : number(e, 0.0);
    b = linear_dynamic(x->b->type) ? b : number(e, 0.0);
    uint32_t equal = TEMP(e, BINARY, BIN_EQ, a, b);
    uint32_t truth = linear_dynamic_truth(e, equal);
    return typed_compare(e, ZX01_I32, x->op == C_TOK_EQUAL ? 1 : 0, truth,
                         linear_word_const(e, 0));
  }
  uint32_t a = typed_cast(e, linear_value(e, x->a), x->a->type, linear_word());
  uint32_t b = typed_cast(e, linear_value(e, x->b), x->b->type, linear_word());
  return typed_binary(e, x->op, a, b, linear_word());
}

static int linear_pointer_operands(CExpr *x) {
  return linear_address_type(x->a->type) || linear_address_type(x->b->type) ||
         linear_dynamic(x->a->type) || linear_dynamic(x->b->type);
}

static uint32_t linear_binary(Emit *e, CExpr *x) {
  if (typed_comparison(x->op)) {
    return typed_truth(e, linear_compare(e, x));
  }
  int pa = linear_address_type(x->a->type), pb = linear_address_type(x->b->type);
  if (x->op == '-' && pa && pb) {
    uint32_t a = linear_value(e, x->a), b = linear_value(e, x->b);
    uint32_t difference = typed_op(e, ZX01_I32, ZX01_SUB, a, b);
    size_t stride = linear_stride(e, x->a->type);
    if (stride != 1) {
      difference = typed_op(e, ZX01_I32, ZX01_SDIV, difference,
                            linear_word_const(e, (uint32_t)stride));
    }
    return typed_cast(e, difference, c99_int_type(C_INT), x->type);
  }
  if ((x->op == '+' || x->op == '-') && (pa || pb)) {
    CExpr *pointer = pa ? x->a : x->b, *index = pa ? x->b : x->a;
    uint32_t base = linear_value(e, pointer);
    uint32_t delta =
        linear_scale(e, linear_value(e, index), index->type, linear_stride(e, x->type));
    return typed_op(e, ZX01_I32, x->op == '-' ? ZX01_SUB : ZX01_ADD, base, delta);
  }
  linear_unsupported(e, x, "this pointer operation");
}

/* The value after a compound assignment, from the old value. */
static uint32_t linear_combine(Emit *e, CExpr *x, uint32_t old, CType *type) {
  if (x->op == '=') {
    return typed_cast(e, linear_value(e, x->b), x->b->type, type);
  }
  if (linear_address_type(type)) {
    uint32_t delta =
        linear_scale(e, linear_value(e, x->b), x->b->type, linear_stride(e, type));
    return typed_op(e, ZX01_I32, x->op == '-' ? ZX01_SUB : ZX01_ADD, old, delta);
  }
  if (c99_is_complex(type) || c99_is_complex(x->b->type)) {
    CType *operation = c99_is_complex(x->b->type) ? x->b->type : type;
    uint32_t left = typed_cast(e, old, type, operation);
    uint32_t right = typed_cast(e, linear_value(e, x->b), x->b->type, operation);
    return typed_cast(e, complex_binary(e, x->op, left, right, operation), operation,
                      type);
  }
  int shift = x->op == C_TOK_SHIFT_LEFT || x->op == C_TOK_SHIFT_RIGHT;
  CType *operation = shift ? c99_promote(e->m->c, type) : x->b->type;
  uint32_t left = typed_cast(e, old, type, operation);
  uint32_t right = linear_value(e, x->b);
  if (shift) {
    right = typed_cast(e, right, x->b->type, operation);
  }
  return typed_cast(e, typed_binary(e, x->op, left, right, operation), operation, type);
}

static uint32_t linear_assign(Emit *e, CExpr *x) {
  CExpr *target = x->a;
  CType *type = target->type;
  if (target->kind == CX_NAME && linear_slot((CVar *)target->cast)) {
    uint32_t module = (uint32_t)e->m->module->index,
             slot = linear_slot((CVar *)target->cast);
    uint32_t old = x->op == '=' ? 0 : TEMP(e, GLOBAL_GET, module, slot);
    uint32_t updated = linear_combine(e, x, old, type);
    EMIT(e, GLOBAL_SET, module, slot, updated);
    return updated;
  }
  if (target->kind == CX_NAME) {
    CVar *var = (CVar *)target->cast;
    if (var->storage == 0 && !variable_memory(var)) {
      uint32_t updated = linear_combine(e, x, var->reg, type);
      move(e, var->reg, updated);
      return var->reg;
    }
  }
  CMember *member = bit_member(target);
  uint32_t address = linear_address(e, target);
  if (member) {
    uint32_t old = x->op == '=' ? 0 : linear_bit_load(e, address, member);
    return linear_bit_store(e, address, linear_combine(e, x, old, member->type),
                            member);
  }
  if (type->kind == C_RECORD) {
    linear_copy(e, address, linear_value(e, x->b), c99_sizeof(e->m->c, type));
    return address;
  }
  uint32_t old = x->op == '=' ? 0 : linear_load(e, address, type);
  uint32_t updated = linear_combine(e, x, old, type);
  linear_store(e, address, updated, type);
  return updated;
}

static uint32_t linear_step(Emit *e, uint32_t v, CType *type, int up) {
  if (c99_is_complex(type)) {
    return complex_increment(e, v, type, up);
  }
  if (linear_address_type(type)) {
    return typed_op(e, ZX01_I32, up ? ZX01_ADD : ZX01_SUB, v,
                    linear_word_const(e, (uint32_t)linear_stride(e, type)));
  }
  return typed_increment(e, v, type, up);
}

static uint32_t linear_update(Emit *e, CExpr *target, int up, int postfix) {
  CType *type = target->type;
  if (target->kind == CX_NAME && linear_slot((CVar *)target->cast)) {
    uint32_t module = (uint32_t)e->m->module->index,
             slot = linear_slot((CVar *)target->cast);
    uint32_t old = TEMP(e, GLOBAL_GET, module, slot);
    uint32_t updated = linear_step(e, old, type, up);
    EMIT(e, GLOBAL_SET, module, slot, updated);
    return postfix ? old : updated;
  }
  if (target->kind == CX_NAME) {
    CVar *var = (CVar *)target->cast;
    if (var->storage == 0 && !variable_memory(var)) {
      if (!postfix) {
        move(e, var->reg, linear_step(e, var->reg, type, up));
        return var->reg;
      }
      uint32_t old = fresh(e);
      move(e, old, var->reg);
      move(e, var->reg, linear_step(e, old, type, up));
      return old;
    }
  }
  CMember *member = bit_member(target);
  uint32_t address = linear_address(e, target);
  if (member) {
    uint32_t old = linear_bit_load(e, address, member);
    uint32_t updated =
        linear_bit_store(e, address, linear_step(e, old, type, up), member);
    return postfix ? old : updated;
  }
  uint32_t old = linear_load(e, address, type);
  uint32_t updated = linear_step(e, old, type, up);
  linear_store(e, address, updated, type);
  return postfix ? old : updated;
}

/* strcmp and strncmp compare unsigned bytes up to the first difference. */
static uint32_t linear_string_compare(Emit *e, uint32_t a, uint32_t b, uint32_t limit) {
  uint32_t result = fresh(e), i = fresh(e);
  move(e, result, linear_word_const(e, 0));
  move(e, i, linear_word_const(e, 0));
  uint32_t top = here(e);
  uint32_t bounded = 0;
  if (limit) {
    bounded = EMIT(e, BRANCH, typed_compare(e, ZX01_I32, 6, i, limit), 0);
  }
  uint32_t ca = TEMP(e, TYPED_LOAD, ZX_LOAD_U8, typed_op(e, ZX01_I32, ZX01_ADD, a, i));
  uint32_t cb = TEMP(e, TYPED_LOAD, ZX_LOAD_U8, typed_op(e, ZX01_I32, ZX01_ADD, b, i));
  uint32_t differ = EMIT(e, BRANCH, typed_compare(e, ZX01_I32, 0, ca, cb), 0);
  uint32_t end =
      EMIT(e, BRANCH, typed_compare(e, ZX01_I32, 1, ca, linear_word_const(e, 0)), 0);
  move(e, i, typed_op(e, ZX01_I32, ZX01_ADD, i, linear_word_const(e, 1)));
  EMIT(e, JUMP, top);
  patch(e, differ, 1, here(e));
  uint32_t less = typed_compare(e, ZX01_I32, 6, ca, cb);
  move(e, result,
       TEMP(e, TYPED_SELECT, less, linear_word_const(e, UINT32_MAX),
            linear_word_const(e, 1)));
  patch(e, end, 1, here(e));
  if (bounded) {
    patch(e, bounded, 1, here(e));
  }
  return result;
}

static uint32_t linear_argument(Emit *e, CExpr *args, size_t index, CType *type) {
  CExpr *arg = argument_at(args, index);
  if (!arg) {
    c99_error(e->m->c, e->line, e->m->module->path, "missing builtin argument");
  }
  return typed_cast(e, linear_value(e, arg), arg->type, type);
}

/* setjmp saves this activation's frame token and site in the jmp_buf as a
   dynamic value. longjmp unwinds through ordinary returns to that frame. */
static uint32_t linear_setjmp(Emit *e, CExpr *x) {
  uint32_t buffer = linear_value(e, x->args);
  uint32_t site = number(e, (double)(e->continuations.count / 2));
  EMIT(e, TYPED_STORE, ZX_STORE_VALUE, buffer, TEMP(e, ARRAY, e->frame, site));
  uint32_t result = fresh(e);
  move(e, result, linear_word_const(e, 0));
  words_push(&e->continuations, here(e));
  words_push(&e->continuations, result);
  return result;
}

static uint32_t linear_longjmp(Emit *e, CExpr *x) {
  uint32_t buffer = linear_value(e, x->args);
  CExpr *arg = x->args->next;
  CType *integer = c99_int_type(C_INT);
  uint32_t value =
      linear_box(e, typed_cast(e, linear_value(e, arg), arg->type, integer), integer);
  uint32_t saved = TEMP(e, TYPED_LOAD, ZX_LOAD_VALUE, buffer);
  EMIT(e, GLOBAL_SET, e->m->shared_module, SLOT_JUMP, TEMP(e, ARRAY, saved, value));
  words_push(&e->unwind, jump(e));
  return undefined_value(e);
}

static uint32_t linear_intrinsic(Emit *e, CExpr *x, const char *name) {
  const char *op = name + 6;
  if (!strcmp(op, "literal_string")) {
    return linear_text(e, x->args);
  }
  if (!strcmp(op, "copy_words")) {
    CType *word = linear_word();
    uint32_t from = linear_argument(e, x->args, 0, word);
    uint32_t words = linear_argument(e, x->args, 1, word);
    uint32_t bytes = typed_op(e, ZX01_I32, ZX01_SHL, words, linear_word_const(e, 2));
    uint32_t to = linear_memory(e, ZX_MEMORY_ALLOC, bytes, bytes, bytes);
    linear_memory(e, ZX_MEMORY_COPY, to, from, bytes);
    return to;
  }
  if (!strcmp(op, "c_setjmp")) {
    return linear_setjmp(e, x);
  }
  if (!strcmp(op, "c_longjmp")) {
    return linear_longjmp(e, x);
  }
  uint32_t v = value_intrinsic(e, x, name);
  if (x->type->kind != C_VALUE) {
    return linear_unbox(e, v, x->type);
  }
  CExpr *boxed = !strcmp(op, "number") ? x->args
                 : !strcmp(op, "box")  ? (x->args ? x->args->next : NULL)
                                       : NULL;
  if (boxed && c99_is_arithmetic(boxed->type)) {
    v = TEMP(e, UNARY, UNARY_POS, v);
  }
  return v;
}

/* Library and ZX value builtins. Returns 0 for an ordinary C function. */
static int linear_builtin(Emit *e, CExpr *x, CVar *var, uint32_t *out) {
  const char *name = var->name;
  if (!strcmp(name, "__zxv_decode_utf8") && x->args && !x->args->next) {
    *out = linear_text(e, x->args);
    return 1;
  }
  if (!strcmp(name, "__zxv_string_from_utf8") && x->args && x->args->next &&
      !x->args->next->next) {
    CType *word = linear_word();
    uint32_t address = linear_argument(e, x->args, 0, word);
    uint32_t bytes = linear_argument(e, x->args, 1, word);
    *out = linear_memory(e, ZX_MEMORY_TEXT_BYTES, address, bytes, bytes);
    return 1;
  }
  if (!strcmp(name, "__zxv_array_from") && x->args && x->args->next &&
      !x->args->next->next) {
    CType *word = linear_word();
    uint32_t address = linear_argument(e, x->args, 0, word);
    uint32_t count = linear_argument(e, x->args, 1, word);
    *out = linear_memory(e, ZX_MEMORY_ARRAY, address, count, count);
    return 1;
  }
  if (var->function ||
      !(var->storage == 1 || !linked_function(e->m->c, name, var->type, NULL))) {
    return 0;
  }
  int special = builtin_special(name);
  int math = special == SPECIAL_NONE ? math_builtin(name) : -1;
  CType *word = linear_word(), *real = c99_int_type(C_DOUBLE);
  CExpr *args = x->args;
  switch (special) {
  case SPECIAL_NONE: {
    if (math < 0) {
      c99_error(e->m->c, x->line, x->file,
                "undefined reference to '%s' in portable ZX image", name);
    }
    CWords values = {0};
    for (CExpr *item = args; item; item = item->next) {
      words_push(&values, linear_box(e, linear_value(e, item), item->type));
    }
    uint32_t v = call_closure(e, TEMP(e, BUILTIN, (uint32_t)math), &values);
    words_free(&values);
    *out = linear_unbox(e, v, x->type);
    return 1;
  }
  case SPECIAL_ZX_VALUE:
    *out = linear_intrinsic(e, x, name);
    return 1;
  case SPECIAL_FABS: {
    uint32_t bits =
        typed_convert(e, 9, ZX01_F64, ZX01_I64, linear_argument(e, args, 0, real));
    uint32_t mask = typed_const(e, ZX01_I64, UINT64_MAX >> 1);
    *out = typed_convert(e, 9, ZX01_I64, ZX01_F64,
                         typed_op(e, ZX01_I64, ZX01_BAND, bits, mask));
    return 1;
  }
  case SPECIAL_FMOD:
    *out = typed_op(e, ZX01_F64, ZX01_FREM, linear_argument(e, args, 0, real),
                    linear_argument(e, args, 1, real));
    return 1;
  case SPECIAL_MEMCPY:
  case SPECIAL_MEMMOVE:
  case SPECIAL_MEMSET: {
    uint32_t to = linear_argument(e, args, 0, word);
    uint32_t from = linear_argument(e, args, 1, word);
    uint32_t bytes = linear_argument(e, args, 2, word);
    linear_memory(e, special == SPECIAL_MEMSET ? ZX_MEMORY_FILL : ZX_MEMORY_COPY, to,
                  from, bytes);
    *out = to;
    return 1;
  }
  case SPECIAL_STRLEN: {
    uint32_t text = linear_argument(e, args, 0, word);
    uint32_t length = linear_memory(e, ZX_MEMORY_LENGTH, text, text, text);
    *out = typed_cast(e, length, word, x->type);
    return 1;
  }
  case SPECIAL_STRCMP:
  case SPECIAL_STRNCMP: {
    uint32_t a = linear_argument(e, args, 0, word);
    uint32_t b = linear_argument(e, args, 1, word);
    uint32_t limit = special == SPECIAL_STRNCMP ? linear_argument(e, args, 2, word) : 0;
    *out = linear_string_compare(e, a, b, limit);
    return 1;
  }
  case SPECIAL_ASSERT_FAIL:
    EMIT(e, THROW, TEMP(e, STRING, name_index(e, "assertion failed")));
    *out = undefined_value(e);
    return 1;
  case SPECIAL_MALLOC: {
    uint32_t bytes = linear_argument(e, args, 0, word);
    *out = linear_memory(e, ZX_MEMORY_ALLOC, bytes, bytes, bytes);
    return 1;
  }
  case SPECIAL_CALLOC: {
    uint32_t count = linear_argument(e, args, 0, word);
    uint32_t size = linear_argument(e, args, 1, word);
    *out = linear_memory(e, ZX_MEMORY_ZEROED, count, size, size);
    return 1;
  }
  case SPECIAL_REALLOC: {
    uint32_t pointer = linear_argument(e, args, 0, word);
    uint32_t bytes = linear_argument(e, args, 1, word);
    *out = linear_memory(e, ZX_MEMORY_RESIZE, pointer, bytes, bytes);
    return 1;
  }
  case SPECIAL_FREE: {
    uint32_t pointer = linear_argument(e, args, 0, word);
    linear_memory(e, ZX_MEMORY_FREE, pointer, pointer, pointer);
    *out = undefined_value(e);
    return 1;
  }
  case SPECIAL_ZX_PRINT:
  case SPECIAL_ZX_SERVICE: {
    CExpr *item = argument_at(args, 0);
    if (!item || argument_count(args) != 1 || item->kind != CX_STRING) {
      c99_error(e->m->c, x->line, x->file, "%s takes one string literal", name);
    }
    uint32_t text = string_index(e, item->text, item->length);
    uint32_t v;
    if (special == SPECIAL_ZX_SERVICE) {
      v = TEMP(e, SERVICE, text);
    } else {
      CWords values = {0};
      words_push(&values, TEMP(e, STRING, text));
      v = call_closure(e, TEMP(e, BUILTIN, 0), &values);
      words_free(&values);
    }
    *out = linear_unbox(e, v, x->type);
    return 1;
  }
  default:
    linear_unsupported(e, x, name);
  }
}

static uint32_t linear_call(Emit *e, CExpr *x) {
  CExpr *callee = x->a;
  CType *signature =
      callee->type->kind == C_POINTER ? callee->type->base : callee->type;
  CFn *direct = NULL;
  SourceModule *owner = e->m->module;
  if (callee->kind == CX_NAME && ((CVar *)callee->cast)->type->kind == C_FUNCTION) {
    CVar *var = (CVar *)callee->cast;
    uint32_t result;
    if (linear_builtin(e, x, var, &result)) {
      return result;
    }
    direct = var->function;
    if (!direct) {
      direct = linked_function(e->m->c, var->name, var->type, &owner);
    }
    if (!direct) {
      c99_error(e->m->c, x->line, x->file,
                "undefined reference to '%s' in portable ZX image", var->name);
    }
  }
  CType *result = signature->base;
  int sret = result->kind == C_RECORD;
  uint32_t destination = sret ? linear_frame(e, result) : 0;
  uint32_t function = 0;
  CWords words = {0};
  if (direct) {
    if (owner != e->m->module) {
      linear_unit_base(e, owner->c99);
    }
    words_push(&words, direct->typed_index);
  } else {
    function = linear_value(e, callee);
  }
  if (sret) {
    words_push(&words,
               direct ? destination : linear_box(e, destination, linear_word()));
  }
  CExpr *item = x->args;
  for (size_t i = 0; item && i < signature->param_count; ++i, item = item->next) {
    CType *parameter = signature->params[i];
    uint32_t v = linear_value(e, item);
    if (parameter->kind == C_RECORD) {
      uint32_t copy = linear_frame(e, parameter);
      linear_copy(e, copy, v, c99_sizeof(e->m->c, parameter));
      v = copy;
    } else {
      v = typed_cast(e, v, item->type, parameter);
    }
    words_push(&words, direct ? v : linear_abi_box(e, v, parameter));
  }
  if (signature->variadic) {
    /* Each argument starts at an eight-byte boundary, as stdarg.h expects. */
    size_t bytes = 0;
    for (CExpr *arg = item; arg; arg = arg->next) {
      bytes += (c99_sizeof(e->m->c, arg->type) + 7) & ~(size_t)7;
    }
    CType *buffer = c99_new_type(e->m->c, C_ARRAY);
    buffer->base = c99_int_type(C_ULLONG);
    buffer->count = bytes ? bytes / 8 : 1;
    uint32_t base = linear_frame(e, buffer);
    size_t offset = 0;
    for (; item; item = item->next) {
      linear_store(e, linear_offset(e, base, offset), linear_value(e, item),
                   item->type);
      offset += (c99_sizeof(e->m->c, item->type) + 7) & ~(size_t)7;
    }
    words_push(&words, direct ? base : linear_box(e, base, linear_word()));
  }
  uint32_t value;
  if (direct) {
    value = temporary(e, ZX_OP_DIRECT, words.data, words.count);
  } else {
    value = call_closure(e, function, &words);
    if (!sret) {
      value = linear_abi_unbox(e, value, result);
    }
  }
  words_free(&words);
  if (e->m->nonlocal_jumps && e->fn->body) {
    uint32_t pending = TEMP(e, GLOBAL_GET, e->m->shared_module, SLOT_JUMP);
    uint32_t normal = EMIT(e, BRANCH, pending, 0);
    words_push(&e->unwind, jump(e));
    patch(e, normal, 1, here(e));
  }
  return sret ? destination : value;
}

static uint32_t linear_name(Emit *e, CVar *var) {
  if (var->type->kind == C_FUNCTION) {
    return linear_function(e, var);
  }
  if (linear_slot(var)) {
    return TEMP(e, GLOBAL_GET, (uint32_t)e->m->module->index, linear_slot(var));
  }
  if (var->storage == 0 && !variable_memory(var)) {
    return var->reg;
  }
  return linear_load(e, linear_variable(e, var), var->type);
}

/* Expression kinds whose linear lowering differs from scalar typed code.
   Returns 0 when the scalar rules apply unchanged. */
static int linear_special(Emit *e, CExpr *x, uint32_t *out) {
  switch (x->kind) {
  case CX_NAME: {
    CVar *var = (CVar *)x->cast;
    if (var->storage == 4) {
      return 0;
    }
    *out = linear_name(e, var);
    return 1;
  }
  case CX_STRING: {
    CStatic *s = static_intern_string(e->m, x);
    *out = linear_offset(e, linear_unit_base(e, NULL), s->offset);
    return 1;
  }
  case CX_CALL:
    *out = linear_call(e, x);
    return 1;
  case CX_INDEX:
  case CX_MEMBER: {
    CMember *member = bit_member(x);
    uint32_t address = linear_address(e, x);
    *out = member ? linear_bit_load(e, address, member)
                  : linear_load(e, address, linear_object(x));
    return 1;
  }
  case CX_COMPOUND: {
    uint32_t address = linear_address(e, x);
    *out = linear_load(e, address, x->cast);
    return 1;
  }
  case CX_ASSIGN:
    *out = linear_assign(e, x);
    return 1;
  case CX_POSTFIX:
    *out = linear_update(e, x->a, x->op == C_TOK_INCREMENT, 1);
    return 1;
  case CX_UNARY:
    if (x->op == C_TOK_INCREMENT || x->op == C_TOK_DECREMENT) {
      *out = linear_update(e, x->a, x->op == C_TOK_INCREMENT, 0);
      return 1;
    }
    if (x->op == '&') {
      *out = x->a->type->kind == C_FUNCTION ? linear_value(e, x->a)
                                            : linear_address(e, x->a);
      return 1;
    }
    if (x->op == '*') {
      uint32_t pointer = linear_value(e, x->a);
      CType *object = linear_object(x);
      *out = object->kind == C_FUNCTION ? pointer : linear_load(e, pointer, object);
      return 1;
    }
    if (c99_is_complex(x->a->type) && (x->op == '-' || x->op == '+' || x->op == '!')) {
      uint32_t v = linear_value(e, x->a);
      if (x->op == '!') {
        uint32_t truth = typed_cast(e, v, x->a->type, c99_int_type(C_BOOL));
        *out = typed_op(e, ZX01_I32, ZX01_XOR, truth, linear_word_const(e, 1));
      } else if (x->op == '-') {
        uint32_t real = TEMP(e, UNARY, UNARY_NEG, component(e, v, "real"));
        uint32_t imag = TEMP(e, UNARY, UNARY_NEG, component(e, v, "imag"));
        *out = complex_value(e, x->type, real, imag);
      } else {
        *out = v;
      }
      return 1;
    }
    if (x->op == '!' && linear_dynamic(x->a->type)) {
      uint32_t truth = linear_dynamic_truth(e, linear_value(e, x->a));
      *out = typed_op(e, ZX01_I32, ZX01_XOR, truth, linear_word_const(e, 1));
      return 1;
    }
    return 0;
  case CX_BINARY:
    if (c99_is_complex(x->a->type) || c99_is_complex(x->b->type)) {
      CType *type = c99_is_complex(x->a->type) ? x->a->type : x->b->type;
      uint32_t a = typed_cast(e, linear_value(e, x->a), x->a->type, type);
      uint32_t b = typed_cast(e, linear_value(e, x->b), x->b->type, type);
      uint32_t v = complex_binary(e, x->op, a, b, type);
      *out = typed_comparison(x->op) ? linear_unbox(e, v, c99_int_type(C_INT)) : v;
      return 1;
    }
    if (!linear_pointer_operands(x)) {
      return 0;
    }
    *out = linear_binary(e, x);
    return 1;
  case CX_SIZEOF_TYPE:
  case CX_ALIGNOF_TYPE: {
    size_t value =
        x->kind == CX_SIZEOF_TYPE ? c99_sizeof(e->m->c, x->cast) : c99_align(x->cast);
    *out = typed_integer(e, x->type, value);
    return 1;
  }
  default:
    return 0;
  }
}

static uint32_t linear_value(Emit *e, CExpr *x) {
  return typed_value(e, x);
}

static void linear_init(Emit *e, uint32_t base, CType *type, CExpr *init) {
  if (!init) {
    return;
  }
  CExpr *string = c99_string_initializer(type, init);
  if (string) {
    size_t unit = c99_width(type->base);
    size_t bytes = type->count * unit;
    if (string->length > bytes) {
      c99_error(e->m->c, string->line, string->file,
                "string initializer exceeds the array");
    }
    uint32_t data =
        byte_string(e, string->text, string->length, string->length < bytes ? unit : 0);
    linear_memory(e, ZX_MEMORY_DATA, base, data, base);
    return;
  }
  if (!linear_aggregate(type)) {
    while (init->kind == CX_INITIALIZER) {
      if (!init->args || init->args->next || init->args->kind == CX_DESIGNATED) {
        c99_error(e->m->c, init->line, init->file,
                  "scalar requires a single initializer");
      }
      init = init->args;
    }
    linear_store(e, base, typed_cast(e, linear_value(e, init), init->type, type), type);
    return;
  }
  if (init->kind != CX_INITIALIZER) {
    if (type->kind == C_RECORD) {
      linear_copy(e, base, linear_value(e, init), c99_sizeof(e->m->c, type));
      return;
    }
    c99_error(e->m->c, init->line, init->file,
              "aggregate initializers require a brace list (documented limitation)");
  }
  /* {0} zero-initializes any aggregate, whose storage is already zero. */
  if (init->args && !init->args->next && init->args->kind == CX_INT &&
      init->args->integer == 0) {
    return;
  }
  size_t position = 0;
  uint32_t watermark = e->registers;
  for (CExpr *item = init->args; item; item = item->next) {
    CExpr *value = item;
    CMember *member = NULL;
    if (item->kind == CX_DESIGNATED && item->a == (CExpr *)1) {
      if (type->kind != C_ARRAY) {
        c99_error(e->m->c, item->line, item->file,
                  "array designator requires an array");
      }
      position = (size_t)item->b;
      value = item->c;
      if (position >= type->count && type->count) {
        c99_error(e->m->c, item->line, item->file,
                  "array designator index %zu exceeds the array", position);
      }
    } else if (item->kind == CX_DESIGNATED) {
      if (type->kind != C_RECORD) {
        c99_error(e->m->c, item->line, item->file,
                  "member designator requires a struct");
      }
      for (CMember *scan = type->record->members; scan; scan = scan->next) {
        if (scan->name && !strcmp(scan->name, item->text)) {
          member = scan;
          break;
        }
      }
      if (!member) {
        c99_error(e->m->c, item->line, item->file, "no member named %s", item->text);
      }
      value = item->c;
    } else if (type->kind == C_RECORD) {
      member = type->record->members;
      size_t skip = position;
      while (member && (!member->name || skip)) {
        if (member->name) {
          skip--;
        }
        member = member->next;
      }
      if (!member) {
        c99_error(e->m->c, item->line, item->file, "too many initializers");
      }
    }
    if (member) {
      uint32_t at = linear_offset(e, base, member->offset);
      if (member->bit_field) {
        linear_bit_store(
            e, at, typed_cast(e, linear_value(e, value), value->type, member->type),
            member);
      } else {
        linear_init(e, at, member->type, value);
      }
    } else {
      if (type->count && position >= type->count) {
        c99_error(e->m->c, item->line, item->file, "too many initializers");
      }
      size_t stride = c99_sizeof(e->m->c, type->base);
      linear_init(e, linear_offset(e, base, position * stride), type->base, value);
    }
    clear_above(e, watermark);
    if (item->kind != CX_DESIGNATED || item->a == (CExpr *)1) {
      position++;
    }
  }
}

static void linear_declare(Emit *e, CVar *var) {
  var->reg = fresh(e);
  if (!variable_memory(var)) {
    move(e, var->reg,
         var->init
             ? typed_cast(e, linear_value(e, var->init), var->init->type, var->type)
             : linear_zero(e, var->type));
    return;
  }
  if (linear_aggregate(var->type) && !var->type->count && var->type->kind == C_ARRAY) {
    linear_unsupported(e, var->init, "a variable-length array");
  }
  move(e, var->reg, linear_frame(e, var->type));
  if (!var->init) {
    return;
  }
  if (linear_aggregate(var->type)) {
    uint32_t zero = linear_word_const(e, 0);
    uint32_t size = linear_word_const(e, (uint32_t)c99_sizeof(e->m->c, var->type));
    linear_memory(e, ZX_MEMORY_FILL, var->reg, zero, size);
  }
  linear_init(e, var->reg, var->type, var->init);
}

static void linear_return(Emit *e, CExpr *expr) {
  CType *result = e->fn->type->base;
  uint32_t v;
  if (expr && result->kind != C_VOID) {
    v = linear_value(e, expr);
    if (result->kind == C_RECORD) {
      linear_copy(e, e->sret_reg, v, c99_sizeof(e->m->c, result));
      v = e->sret_reg;
    } else {
      v = typed_cast(e, v, expr->type, result);
    }
  } else {
    if (expr) {
      linear_value(e, expr);
    }
    v = result->kind == C_VOID     ? undefined_value(e)
        : result->kind == C_RECORD ? e->sret_reg
                                   : linear_zero(e, result);
  }
  normal_termination(e);
  EMIT(e, RETURN, v);
}

/* Enter the frame and read the static base once per call, then leave the
   frame before every return. Branch targets shift past the prologue. */
static void linear_prologue(Emit *e) {
  if (!e->static_used && !e->frame_bytes) {
    return;
  }
  ZxFunction *out = output(e);
  ZxInstruction *body = out->code;
  uint32_t length = out->length;
  out->code = NULL;
  out->length = 0;
  e->code = (CodeBuffer){0};
  e->registers = e->peak;
  if (e->static_used) {
    EMIT(e, GLOBAL_GET, e->static_reg, (uint32_t)e->m->module->index,
         SLOT_STATIC_BLOCK);
  }
  uint32_t size = 0, left = 0;
  if (e->frame_bytes) {
    size = linear_word_const(e, (uint32_t)((e->frame_bytes + 15) & ~(size_t)15));
    EMIT(e, TYPED_MEMORY, e->frame_reg, ZX_MEMORY_ENTER, size, size, size);
    left = fresh(e);
  }
  uint32_t *map = resize_array(NULL, (size_t)length + 1, sizeof *map);
  uint32_t at = here(e);
  for (uint32_t i = 0; i < length; i++) {
    map[i] = at;
    at += body[i].op == ZX_OP_RETURN && size ? 2 : 1;
  }
  map[length] = at;
  for (uint32_t i = 0; i < length; i++) {
    ZxInstruction *op = &body[i];
    if (op->op == ZX_OP_RETURN && size) {
      EMIT(e, TYPED_MEMORY, left, ZX_MEMORY_LEAVE, size, size, size);
    }
    if (op->op == ZX_OP_JUMP) {
      EMIT(e, JUMP, map[op->args[0]]);
    } else if (op->op == ZX_OP_BRANCH) {
      EMIT(e, BRANCH, op->args[0], map[op->args[1]]);
    } else {
      emit_words(e, op->op, op->args, op->count);
    }
  }
  free(map);
  free(body);
}

static void linear_emitter(Emit *e, CModule *m, CFn *fn, uint32_t index) {
  *e = (Emit){0};
  e->frontend = m->frontend;
  e->module = m->module;
  e->m = m;
  e->fn = fn;
  e->index = index;
  e->block = -1;
  enter_block(e);
}

static unsigned char linear_tag(Emit *e, CType *t) {
  if (t->kind == C_VOID) {
    return ZX01_TYPED_TAG | ZX01_VOID;
  }
  uint32_t kind = linear_kind(e, t);
  return kind == ZX01_DYN ? 255 : (unsigned char)(ZX01_TYPED_TAG | kind);
}

static size_t linear_arity(CFn *fn) {
  size_t count = fn->type->base->kind == C_RECORD;
  for (CVar *v = fn->params; v; v = v->next) {
    count++;
  }
  return count;
}

/* The typed body: an aggregate result goes to the caller's address, passed
   first, and variadic arguments arrive as the address of their buffer. */
static void emit_linear_body(CModule *m, CFn *fn) {
  Emit e;
  linear_emitter(&e, m, fn, fn->typed_index);
  ZxFunction *out = &m->program->functions[e.index];
  CType *result = fn->type->base;
  *out = (ZxFunction){.name = frontend_name(m->frontend, fn->name),
                      .module = (uint32_t)m->module->index,
                      .source_line = (uint32_t)fn->line,
                      .result = linear_tag(&e, result)};
  e.static_reg = fresh(&e);
  e.frame_reg = fresh(&e);
  size_t arity = linear_arity(fn);
  out->arity = out->locals = (uint32_t)arity;
  out->parameters = resize_array(NULL, arity ? arity : 1, 1);
  uint32_t position = 0;
  if (result->kind == C_RECORD) {
    out->parameters[position] = ZX01_TYPED_TAG | ZX01_I32;
    e.sret_reg = fresh(&e);
    move(&e, e.sret_reg, TEMP(&e, LOCAL_GET, position++));
  }
  for (CVar *v = fn->params; v; v = v->next, position++) {
    out->parameters[position] = linear_tag(&e, v->type);
    uint32_t incoming = TEMP(&e, LOCAL_GET, position);
    v->reg = fresh(&e);
    if (v->type->kind != C_RECORD && variable_memory(v)) {
      move(&e, v->reg, linear_frame(&e, v->type));
      linear_store(&e, v->reg, incoming, v->type);
    } else {
      move(&e, v->reg, incoming);
    }
  }
  if (m->nonlocal_jumps) {
    e.frame = TEMP(&e, ARRAY);
  }
  e.reserved = e.registers;
  statement(&e, fn->body);
  linear_return(&e, NULL);
  emit_unwind(&e);
  resolve_gotos(&e);
  linear_prologue(&e);
  out->registers = e.peak;
  free(e.parents);
}

/* Closures, exports and calls through function pointers enter here with
   dynamic values, which convert to and from the typed body's ABI. */
static void emit_linear_entry(CModule *m, CFn *fn) {
  Emit e;
  linear_emitter(&e, m, fn, (uint32_t)fn->index);
  ZxFunction *out = &m->program->functions[e.index];
  CType *result = fn->type->base;
  *out = (ZxFunction){.name = frontend_name(m->frontend, fn->name),
                      .module = (uint32_t)m->module->index,
                      .source_line = (uint32_t)fn->line,
                      .result = 255};
  size_t arity = linear_arity(fn);
  out->arity = out->locals = (uint32_t)arity;
  out->parameters = resize_array(NULL, arity ? arity : 1, 1);
  CWords words = {0};
  words_push(&words, fn->typed_index);
  uint32_t position = 0;
  if (result->kind == C_RECORD) {
    out->parameters[position] = ZX_NUMBER;
    uint32_t incoming = TEMP(&e, LOCAL_GET, position++);
    words_push(&words, linear_unbox(&e, incoming, linear_word()));
  }
  for (CVar *v = fn->params; v; v = v->next, position++) {
    out->parameters[position] = linear_dynamic(v->type)        ? 255
                                : c99_is_wide_integer(v->type) ? ZX_OBJECT
                                                               : ZX_NUMBER;
    uint32_t incoming = TEMP(&e, LOCAL_GET, position);
    words_push(&words, linear_abi_unbox(&e, incoming, v->type));
  }
  uint32_t value = temporary(&e, ZX_OP_DIRECT, words.data, words.count);
  words_free(&words);
  value = result->kind == C_VOID     ? undefined_value(&e)
          : result->kind == C_RECORD ? linear_box(&e, value, linear_word())
                                     : linear_abi_box(&e, value, result);
  EMIT(&e, RETURN, value);
  out->registers = e.peak;
  free(e.parents);
}

/* The unit's static base, running its initializer first when needed. */
static void emit_linear_static(CModule *m, CFn *base, uint32_t index, uint32_t init) {
  Emit e;
  linear_emitter(&e, m, base, index);
  ZxFunction *out = &m->program->functions[index];
  *out = (ZxFunction){.name = frontend_name(m->frontend, "__c_static"),
                      .module = (uint32_t)m->module->index,
                      .source_line = 1,
                      .result = ZX01_TYPED_TAG | ZX01_I32};
  out->parameters = resize_array(NULL, 1, 1);
  out->parameters[0] = ZX_VOID;
  uint32_t module = (uint32_t)m->module->index;
  uint32_t value = fresh(&e);
  EMIT(&e, GLOBAL_GET, value, module, SLOT_STATIC_BLOCK);
  uint32_t missing = typed_compare(&e, ZX01_I32, 0, value, linear_word_const(&e, 0));
  uint32_t ready = EMIT(&e, BRANCH, missing, 0);
  TEMP(&e, CALL, TEMP(&e, CLOSURE, init));
  EMIT(&e, GLOBAL_GET, value, module, SLOT_STATIC_BLOCK);
  patch(&e, ready, 1, here(&e));
  EMIT(&e, RETURN, value);
  out->registers = e.peak;
  free(e.parents);
}

/* Publish closures, then allocate and fill the static area once. */
static void emit_linear_init(CModule *m, CFn *init, uint32_t index) {
  C99 *c = m->c;
  Emit e;
  linear_emitter(&e, m, init, index);
  ZxFunction *out = &m->program->functions[index];
  *out = (ZxFunction){.name = frontend_name(m->frontend, "__c_init"),
                      .module = (uint32_t)m->module->index,
                      .source_line = 1,
                      .result = 255};
  out->parameters = resize_array(NULL, 1, 1);
  out->parameters[0] = ZX_VOID;
  uint32_t module = (uint32_t)m->module->index;
  uint32_t current = TEMP(&e, GLOBAL_GET, module, SLOT_STATIC_BLOCK);
  uint32_t missing = typed_compare(&e, ZX01_I32, 0, current, linear_word_const(&e, 0));
  uint32_t ready = EMIT(&e, BRANCH, missing, 0);
  static const int helpers[] = {HELPER_VALUE_BIND, HELPER_VALUE_PARTIAL};
  for (size_t i = 0; i < sizeof helpers / sizeof *helpers; i++) {
    uint32_t closure = TEMP(&e, CLOSURE, c->function_base + (uint32_t)helpers[i]);
    EMIT(&e, GLOBAL_SET, module, SLOT_HELPERS + (uint32_t)helpers[i], closure);
  }
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined) {
      uint32_t closure = TEMP(&e, CLOSURE, (uint32_t)fn->index);
      EMIT(&e, GLOBAL_SET, module, (uint32_t)fn->slot, closure);
    }
  }
  uint32_t one = linear_word_const(&e, 1);
  uint32_t bytes = linear_word_const(&e, (uint32_t)m->static_bytes);
  e.static_reg = fresh(&e);
  EMIT(&e, TYPED_MEMORY, e.static_reg, ZX_MEMORY_ZEROED, one, bytes, one);
  EMIT(&e, GLOBAL_SET, module, SLOT_STATIC_BLOCK, e.static_reg);
  e.reserved = e.registers;
  for (CStatic *s = m->statics; s; s = s->next) {
    if (s->var && s->var->pointer_slot) {
      CExpr *init = s->init;
      while (init && init->kind == CX_INITIALIZER && init->args) {
        init = init->args;
      }
      uint32_t value =
          init ? typed_cast(&e, linear_value(&e, init), init->type, s->var->type)
               : linear_zero(&e, s->var->type);
      EMIT(&e, GLOBAL_SET, module, s->var->pointer_slot, value);
      clear_above(&e, e.reserved);
      continue;
    }
    uint32_t at = linear_offset(&e, e.static_reg, s->offset);
    if (!s->var) {
      uint32_t data = byte_string(&e, s->text, s->length, s->unit);
      linear_memory(&e, ZX_MEMORY_DATA, at, data, at);
    } else if (s->init) {
      linear_init(&e, at, s->var->type, s->init);
    }
    clear_above(&e, e.reserved);
  }
  if (c->initializer) {
    TEMP(&e, DIRECT, c->initializer->typed_index);
  }
  patch(&e, ready, 1, here(&e));
  EMIT(&e, RETURN, undefined_value(&e));
  out->registers = e.peak;
  free(e.parents);
}

/* A C value as a dynamic operand for ZX value operations. */
static uint32_t expression(Emit *e, CExpr *expr) {
  return linear_box(e, linear_value(e, expr), expr->type);
}

/* ---------- statements ---------- */

static void clear_above(Emit *e, uint32_t watermark) {
  if (e->registers > watermark) {
    EMIT(e, CLEAR, watermark, e->registers - watermark);
    e->registers = watermark;
  }
}

/* Drops temporaries above the reserved watermark after a statement. */
static void clear_temps(Emit *e) {
  clear_above(e, e->reserved);
}

static void declare_variable(Emit *e, CVar *var) {
  if (var->storage == 3) {
    return; /* typedef: no runtime object */
  }
  if (var->storage == 1 || var->storage == 2) {
    return; /* static storage initializes in the module init function */
  }
  linear_declare(e, var);
}

static uint64_t switch_case_bits(CLoopCtx *ctx, uint64_t value) {
  return c99_is_wide_integer(ctx->switch_type) ? value : (uint32_t)value;
}

/* Collects case labels for the innermost switch, stopping at nested
 * switches. Duplicate values fail the same way C requires. */
static void collect_cases(Emit *e, CStmt *stmt, CLoopCtx *ctx) {
  if (!stmt) {
    return;
  }
  switch (stmt->kind) {
  case CS_CASE: {
    uint64_t bits = switch_case_bits(ctx, stmt->case_value);
    for (size_t i = 0; i < ctx->case_count; i++) {
      if (ctx->case_values[i] == bits) {
        c99_error(e->m->c, stmt->line, stmt->file, "duplicate case value 0x%llx",
                  (unsigned long long)stmt->case_value);
      }
    }
    if (ctx->case_count == ctx->case_capacity) {
      ctx->case_capacity = ctx->case_capacity ? ctx->case_capacity * 2 : 8;
      ctx->case_values =
          resize_array(ctx->case_values, ctx->case_capacity, sizeof *ctx->case_values);
      ctx->case_positions = resize_array(ctx->case_positions, ctx->case_capacity,
                                         sizeof *ctx->case_positions);
      ctx->case_jumps =
          resize_array(ctx->case_jumps, ctx->case_capacity, sizeof *ctx->case_jumps);
    }
    ctx->case_values[ctx->case_count++] = bits;
    collect_cases(e, stmt->body, ctx);
    return;
  }
  case CS_DEFAULT:
    if (ctx->has_default) {
      c99_error(e->m->c, stmt->line, stmt->file, "multiple default labels");
    }
    ctx->has_default = 1;
    collect_cases(e, stmt->body, ctx);
    return;
  case CS_SWITCH:
    return; /* nested switches own their labels */
  case CS_BLOCK:
    for (CStmt *n = stmt->list; n; n = n->next) {
      collect_cases(e, n, ctx);
    }
    return;
  case CS_IF:
    collect_cases(e, stmt->body, ctx);
    collect_cases(e, stmt->else_body, ctx);
    return;
  case CS_WHILE:
  case CS_DO:
  case CS_FOR:
    collect_cases(e, stmt->body, ctx);
    return;
  case CS_LABEL:
    collect_cases(e, stmt->body, ctx);
    return;
  default:
    return;
  }
}

static void normal_termination(Emit *e) {
  if (e->m->exit_handlers && e->module == e->frontend->entry &&
      !strcmp(e->fn->name, "main")) {
    uint32_t callback = TEMP(e, CLOSURE, (uint32_t)e->m->exit_handlers->index);
    TEMP(e, CALL, callback);
  }
}

static void statement(Emit *e, CStmt *stmt) {
  if (stmt && stmt->line) {
    EMIT(e, LINE, (uint32_t)stmt->line);
  }
  switch (stmt ? stmt->kind : CS_EMPTY) {
  case CS_BLOCK: {
    uint32_t reserved = e->reserved;
    int previous = enter_block(e);
    for (CStmt *n = stmt->list; n; n = n->next) {
      statement(e, n);
    }
    if (e->registers > e->reserved) {
      EMIT(e, CLEAR, e->reserved, e->registers - e->reserved);
    }
    e->registers = e->reserved;
    e->reserved = reserved;
    e->block = previous;
    break;
  }
  case CS_DECL: {
    for (CStmt *n = stmt->list; n; n = n->next) {
      CVar *var = (CVar *)n->expr;
      if (var) {
        declare_variable(e, var);
      }
    }
    e->reserved = e->registers;
    break;
  }
  case CS_EXPR:
    if (stmt->expr) {
      typed_value(e, stmt->expr);
    }
    break;
  case CS_IF: {
    uint32_t condition = branch_condition(e, stmt->expr);
    uint32_t at = EMIT(e, BRANCH, condition, 0);
    statement(e, stmt->body);
    if (stmt->else_body) {
      uint32_t done = jump(e);
      patch(e, at, 1, here(e));
      statement(e, stmt->else_body);
      patch(e, done, 0, here(e));
    } else {
      patch(e, at, 1, here(e));
    }
    break;
  }
  case CS_WHILE: {
    uint32_t top = here(e);
    uint32_t condition = branch_condition(e, stmt->expr);
    uint32_t at = EMIT(e, BRANCH, condition, 0);
    CLoopCtx ctx = {0};
    ctx.parent = e->loops;
    e->loops = &ctx;
    statement(e, stmt->body);
    EMIT(e, JUMP, top);
    patch(e, at, 1, here(e));
    for (size_t i = 0; i < ctx.breaks.count; i++) {
      patch(e, ctx.breaks.data[i], 0, here(e));
    }
    for (size_t i = 0; i < ctx.continues.count; i++) {
      patch(e, ctx.continues.data[i], 0, top);
    }
    words_free(&ctx.breaks);
    words_free(&ctx.continues);
    e->loops = ctx.parent;
    break;
  }
  case CS_DO: {
    uint32_t top = here(e);
    CLoopCtx ctx = {0};
    ctx.parent = e->loops;
    e->loops = &ctx;
    statement(e, stmt->body);
    uint32_t condition_at = here(e);
    uint32_t condition = branch_condition(e, stmt->expr);
    uint32_t at = EMIT(e, BRANCH, condition, 0);
    EMIT(e, JUMP, top);
    patch(e, at, 1, here(e));
    for (size_t i = 0; i < ctx.breaks.count; i++) {
      patch(e, ctx.breaks.data[i], 0, here(e));
    }
    for (size_t i = 0; i < ctx.continues.count; i++) {
      patch(e, ctx.continues.data[i], 0, condition_at);
    }
    words_free(&ctx.breaks);
    words_free(&ctx.continues);
    e->loops = ctx.parent;
    break;
  }
  case CS_FOR: {
    if (stmt->list) {
      statement(e, stmt->list);
    }
    uint32_t top = here(e);
    uint32_t exit_patch = 0;
    if (stmt->expr) {
      uint32_t condition = branch_condition(e, stmt->expr);
      exit_patch = EMIT(e, BRANCH, condition, 0);
    }
    CLoopCtx ctx = {0};
    ctx.parent = e->loops;
    e->loops = &ctx;
    statement(e, stmt->body);
    uint32_t step = here(e);
    if (stmt->else_body && stmt->else_body->expr) {
      typed_value(e, stmt->else_body->expr);
    }
    EMIT(e, JUMP, top);
    if (exit_patch) {
      patch(e, exit_patch, 1, here(e));
    }
    for (size_t i = 0; i < ctx.breaks.count; i++) {
      patch(e, ctx.breaks.data[i], 0, here(e));
    }
    for (size_t i = 0; i < ctx.continues.count; i++) {
      patch(e, ctx.continues.data[i], 0, step);
    }
    words_free(&ctx.breaks);
    words_free(&ctx.continues);
    e->loops = ctx.parent;
    break;
  }
  case CS_SWITCH: {
    uint32_t value = typed_value(e, stmt->expr);
    CLoopCtx ctx = {0};
    ctx.parent = e->loops;
    ctx.is_switch = 1;
    ctx.switch_type = stmt->expr->type;
    collect_cases(e, stmt->body, &ctx);
    e->loops = &ctx;
    CLoopCtx *previous_switch = e->switch_ctx;
    e->switch_ctx = &ctx;
    for (size_t i = 0; i < ctx.case_count; i++) {
      uint32_t label = typed_integer(e, ctx.switch_type, ctx.case_values[i]);
      uint32_t eq = typed_compare(e, typed_kind(ctx.switch_type), 0, value, label);
      uint32_t at = EMIT(e, BRANCH, eq, 0);
      ctx.case_jumps[i] = jump(e);
      patch(e, at, 1, here(e));
    }
    uint32_t default_jump = jump(e);
    statement(e, stmt->body);
    uint32_t end = here(e);
    for (size_t i = 0; i < ctx.case_count; i++) {
      patch(e, ctx.case_jumps[i], 0, ctx.case_positions[i]);
    }
    patch(e, default_jump, 0, ctx.has_default ? ctx.default_position : end);
    for (size_t i = 0; i < ctx.breaks.count; i++) {
      patch(e, ctx.breaks.data[i], 0, end);
    }
    free(ctx.case_values);
    free(ctx.case_positions);
    free(ctx.case_jumps);
    words_free(&ctx.breaks);
    words_free(&ctx.continues);
    e->loops = ctx.parent;
    e->switch_ctx = previous_switch;
    break;
  }
  case CS_CASE: {
    CLoopCtx *ctx = e->switch_ctx;
    if (!ctx) {
      c99_error(e->m->c, stmt->line, stmt->file, "case label not within a switch");
    }
    uint64_t bits = switch_case_bits(ctx, stmt->case_value);
    for (size_t i = 0; i < ctx->case_count; i++) {
      if (ctx->case_values[i] == bits) {
        ctx->case_positions[i] = here(e);
        return;
      }
    }
    c99_error(e->m->c, stmt->line, stmt->file, "unregistered case value");
  }
  case CS_DEFAULT: {
    CLoopCtx *ctx = e->switch_ctx;
    if (!ctx) {
      c99_error(e->m->c, stmt->line, stmt->file, "default label not within a switch");
    }
    ctx->default_position = here(e);
    break;
  }
  case CS_BREAK: {
    CLoopCtx *ctx = e->loops;
    if (!ctx) {
      c99_error(e->m->c, stmt->line, stmt->file, "break outside a loop or switch");
    }
    words_push(&ctx->breaks, jump(e));
    break;
  }
  case CS_CONTINUE: {
    CLoopCtx *ctx = e->loops;
    while (ctx && ctx->is_switch) {
      ctx = ctx->parent;
    }
    if (!ctx) {
      c99_error(e->m->c, stmt->line, stmt->file, "continue outside a loop");
    }
    words_push(&ctx->continues, jump(e));
    break;
  }
  case CS_RETURN:
    linear_return(e, stmt->expr);
    break;
  case CS_GOTO: {
    CLabelNode *node = resize_array(NULL, 1, sizeof *node);
    *node = (CLabelNode){.name = stmt->text, .block = e->block, .at = jump(e)};
    node->next = e->gotos;
    e->gotos = node;
    break;
  }
  case CS_LABEL: {
    for (CLabelNode *l = e->labels; l; l = l->next) {
      if (!strcmp(l->name, stmt->text)) {
        c99_error(e->m->c, stmt->line, stmt->file, "duplicate label '%s'", stmt->text);
      }
    }
    CLabelNode *node = resize_array(NULL, 1, sizeof *node);
    *node = (CLabelNode){.name = stmt->text, .block = e->block, .at = here(e)};
    node->next = e->labels;
    e->labels = node;
    break;
  }
  case CS_EMPTY:
  default:
    break;
  }
  clear_temps(e);
}

/* ---------- function emission ---------- */

/* Unwind ordinary C calls by returning through their dispatchers. No native
 * stack address escapes. A unique frame token distinguishes recursive calls
 * to the same setjmp site, and only the matching frame resumes execution. */
static void emit_unwind(Emit *e) {
  if (e->unwind.count) {
    for (size_t i = 0; i < e->unwind.count; i++) {
      patch(e, e->unwind.data[i], 0, here(e));
    }
    e->registers = e->peak;
    if (e->continuations.count) {
      uint32_t pending = TEMP(e, GLOBAL_GET, e->m->shared_module, SLOT_JUMP);
      uint32_t saved = TEMP(e, GET, pending, const32(e, 0));
      uint32_t owner = TEMP(e, GET, saved, const32(e, 0));
      uint32_t outer = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_EQ, owner, e->frame), 0);
      uint32_t site = TEMP(e, GET, saved, const32(e, 1));
      uint32_t value = TEMP(e, GET, pending, const32(e, 1));
      EMIT(e, GLOBAL_SET, e->m->shared_module, SLOT_JUMP, undefined_value(e));
      for (size_t i = 0; i < e->continuations.count; i += 2) {
        uint32_t next =
            EMIT(e, BRANCH, TEMP(e, BINARY, BIN_EQ, site, const32(e, i / 2)), 0);
        move(e, e->continuations.data[i + 1],
             linear_unbox(e, value, c99_int_type(C_INT)));
        EMIT(e, JUMP, e->continuations.data[i]);
        patch(e, next, 1, here(e));
      }
      patch(e, outer, 1, here(e));
    }
    if (!strcmp(e->fn->name, "main")) {
      EMIT(e, THROW, TEMP(e, STRING, name_index(e, "invalid longjmp target")));
    } else {
      CType *result = e->fn->type->base;
      EMIT(e, RETURN,
           result->kind == C_VOID     ? undefined_value(e)
           : result->kind == C_RECORD ? e->sret_reg
                                      : linear_zero(e, result));
    }
  }
  words_free(&e->unwind);
  words_free(&e->continuations);
}

/* ---------- helper functions lowered as real ZX code ---------- */

typedef struct {
  CModule *m;
  Emit e;
} Helper;

static void helper_begin(Helper *h, CModule *m, uint32_t index, int helper,
                         size_t arity, const unsigned char *parameters) {
  h->m = m;
  Emit *e = &h->e;
  *e = (Emit){0};
  e->frontend = m->frontend;
  e->module = m->module;
  e->m = m;
  e->index = index;
  e->block = -1;
  enter_block(e);
  ZxFunction *out = &m->program->functions[index];
  *out = (ZxFunction){.name = frontend_name(m->frontend, helper_names[helper]),
                      .module = (uint32_t)m->module->index,
                      .result = 255,
                      .captures = 0};
  out->arity = (uint32_t)arity;
  out->locals = (uint32_t)arity;
  out->parameters = resize_array(NULL, arity ? arity : 1, 1);
  for (size_t i = 0; i < arity; i++) {
    out->parameters[i] = parameters[i];
  }
}

static void helper_end(Helper *h) {
  ZxFunction *out = &h->m->program->functions[h->e.index];
  out->registers = h->e.registers;
  free(h->e.parents);
}

static void emit_helper(CModule *m, int helper, uint32_t index) {
  Helper h;
  switch (helper) {
  case HELPER_VALUE_BIND:
  case HELPER_VALUE_PARTIAL: {
    static const unsigned char any_two[] = {255, 255};
    helper_begin(&h, m, index, helper, 2, any_two);
    uint32_t function = TEMP(&h.e, CELL_LOCAL, 0);
    uint32_t context = TEMP(&h.e, CELL_LOCAL, 1);
    unsigned body =
        helper == HELPER_VALUE_BIND ? HELPER_VALUE_CALLBACK : HELPER_VALUE_FORWARD;
    uint32_t callback =
        TEMP(&h.e, CLOSURE, m->c->function_base + body, function, context);
    EMIT(&h.e, RETURN, callback);
    break;
  }
  case HELPER_VALUE_FORWARD:
  case HELPER_VALUE_CALLBACK: {
    helper_begin(&h, m, index, helper, 0, NULL);
    output(&h.e)->captures = 2;
    uint32_t function = TEMP(&h.e, CAPTURE_GET, 0);
    uint32_t context = TEMP(&h.e, CAPTURE_GET, 1);
    uint32_t arguments = TEMP(&h.e, VARARGS, 0);
    if (helper == HELPER_VALUE_FORWARD) {
      /* Pass the context as one argument, even when it is itself an array. */
      uint32_t single = TEMP(&h.e, BOOLEAN, 0);
      uint32_t spread = TEMP(&h.e, BOOLEAN, 1);
      EMIT(&h.e, RETURN,
           TEMP(&h.e, CALL_SPREAD, function, context, single, arguments, spread));
      break;
    }
    /* VARARGS carries Lua's multiple-return marker in the native runtime.
     * A C callback exposes an ordinary ZX array, including when returned. */
    uint32_t values = TEMP(&h.e, SPREAD_ARRAY, arguments, TEMP(&h.e, BOOLEAN, 1));
    EMIT(&h.e, RETURN, TEMP(&h.e, CALL, function, context, values));
    break;
  }
  default:
    break;
  }
  helper_end(&h);
}

/* strncmp takes (pointers, size_t number). */

/* ---------- aggregate initializers ---------- */

/* ---------- module driver ---------- */

/* Maps a C type onto the host Type captured in the image's descriptor table.
 * Arithmetic widens to number, complex crosses as its {real, imag} object and
 * 64-bit integers as {lo, hi}; pointer-to-function narrows to a ZX function,
 * and everything else crosses the dynamic boundary as a raw word the module's
 * own code produced, so the host contract stays opaque. */
Type *c99_host_type(Frontend *f, CType *t) {
  if (t->kind == C_VALUE) {
    /* A dynamic value crosses the boundary with no static contract,
       like a Lua export: the checker reads it as any. */
    return frontend_primitive(f, TYPE_ANY);
  }
  if (c99_is_complex(t)) {
    Type *host = frontend_primitive(f, ZX_OBJECT);
    Symbol *real = source_alloc(&f->arena, sizeof *real);
    Symbol *imag = source_alloc(&f->arena, sizeof *imag);
    *real = (Symbol){
        .name = "real", .type = frontend_primitive(f, ZX_NUMBER), .next = imag};
    *imag = (Symbol){.name = "imag", .type = frontend_primitive(f, ZX_NUMBER)};
    host->properties = real;
    return host;
  }
  if (c99_is_wide_integer(t)) {
    Type *host = frontend_primitive(f, ZX_OBJECT);
    Symbol *lo = source_alloc(&f->arena, sizeof *lo);
    Symbol *hi = source_alloc(&f->arena, sizeof *hi);
    *lo = (Symbol){.name = "lo", .type = frontend_primitive(f, ZX_NUMBER), .next = hi};
    *hi = (Symbol){.name = "hi", .type = frontend_primitive(f, ZX_NUMBER)};
    host->properties = lo;
    return host;
  }
  if (c99_is_arithmetic(t) || t->kind == C_ENUM) {
    return frontend_primitive(f, ZX_NUMBER);
  }
  if (t->kind == C_BOOL) {
    return frontend_primitive(f, ZX_BOOLEAN);
  }
  if (t->kind == C_POINTER && t->base->kind == C_FUNCTION) {
    return c99_host_type(f, t->base);
  }
  if (t->kind == C_FUNCTION) {
    CType *fn = t;
    Type *host = frontend_primitive(f, ZX_FUNCTION);
    host->arity = fn->param_count;
    host->required = fn->param_count;
    host->parameters = source_alloc(&f->arena, (fn->param_count ? fn->param_count : 1) *
                                                   sizeof *host->parameters);
    for (size_t i = 0; i < fn->param_count; i++) {
      host->parameters[i] = c99_host_type(f, fn->params[i]);
    }
    host->result = fn->base->kind == C_VOID ? frontend_primitive(f, TYPE_UNKNOWN)
                                            : c99_host_type(f, fn->base);
    return host;
  }
  return frontend_primitive(f, TYPE_UNKNOWN);
}

/* Builds a synthetic CFn for the module initializer so expression() and
 * statement() work on it without touching a user function. */
typedef struct {
  CFn base;
  CVar param_storage;
} InitFn;

/* A positional zx_value signature already has the closure ABI. Direct calls,
 * callbacks and exports can share one body without conversion or repacking. */
static int shared_value_entry(const CFn *fn) {
  if (fn->type->variadic || fn->type->base->kind != C_VALUE) {
    return 0;
  }
  for (const CVar *v = fn->params; v; v = v->next) {
    if (v->type->kind != C_VALUE) {
      return 0;
    }
  }
  return 1;
}

/* Only bodies requiring an entry adapter need an additional function slot. */
static uint32_t typed_functions(C99 *c, uint32_t first) {
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    fn->typed = fn->defined && fn->body != NULL;
  }
  uint32_t count = 0;
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->typed) {
      fn->typed_index = shared_value_entry(fn) ? (uint32_t)fn->index : first + count++;
    }
  }
  return count;
}

/* Like any C compiler, a unit keeps only the internal-linkage functions that
 * something can reach. Header libraries define their routines as static
 * inline functions; lowering every one of them would decode, compile and
 * allocate an initializer closure for code no body calls, in each image that
 * carries the unit. The walk mirrors prescan_expr and prescan_stmt. */
typedef struct {
  C99 *c;
  CFn **pending;
  size_t count, capacity;
} Reach;

static void reach_stmt(Reach *r, CStmt *s);

static void reach_function(Reach *r, CFn *fn) {
  if (!fn || !fn->defined || fn->reached) {
    return;
  }
  fn->reached = 1;
  if (r->count == r->capacity) {
    r->capacity = r->capacity ? r->capacity * 2 : 64;
    r->pending = resize_array(r->pending, r->capacity, sizeof *r->pending);
  }
  r->pending[r->count++] = fn;
}

/* A block-scope or forward declaration may name the definition without
   carrying it; resolve the name in the unit as the lowering would. */
static CFn *named_function(C99 *c, CVar *var) {
  if (var->function) {
    return var->function;
  }
  if (var->definition && var->definition->function) {
    return var->definition->function;
  }
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && !strcmp(fn->name, var->name)) {
      return fn;
    }
  }
  return NULL;
}

static void reach_expr(Reach *r, CExpr *e) {
  if (!e) {
    return;
  }
  switch (e->kind) {
  case CX_NAME: {
    CVar *var = (CVar *)e->cast;
    if (var->type->kind == C_FUNCTION) {
      reach_function(r, named_function(r->c, var));
    }
    return;
  }
  case CX_STRING:
  case CX_INT:
  case CX_FLOAT:
  case CX_SIZEOF_TYPE:
  case CX_ALIGNOF_TYPE:
    return;
  case CX_COMPOUND:
    reach_expr(r, e->b);
    return;
  case CX_INITIALIZER:
    for (CExpr *item = e->args; item; item = item->next) {
      reach_expr(r, item);
    }
    return;
  case CX_DESIGNATED:
    reach_expr(r, e->c);
    return;
  case CX_MEMBER:
    reach_expr(r, e->a);
    return;
  default:
    reach_expr(r, e->a);
    reach_expr(r, e->b);
    reach_expr(r, e->c);
    for (CExpr *arg = e->args; arg; arg = arg->next) {
      reach_expr(r, arg);
    }
    return;
  }
}

static void reach_stmt(Reach *r, CStmt *s) {
  if (!s) {
    return;
  }
  switch (s->kind) {
  case CS_BLOCK:
    for (CStmt *n = s->list; n; n = n->next) {
      reach_stmt(r, n);
    }
    break;
  case CS_DECL:
    for (CStmt *n = s->list; n; n = n->next) {
      CVar *var = (CVar *)n->expr;
      if (var) {
        reach_expr(r, var->init);
      }
    }
    break;
  case CS_EXPR:
  case CS_RETURN:
    reach_expr(r, s->expr);
    break;
  case CS_IF:
  case CS_WHILE:
  case CS_DO:
  case CS_SWITCH:
    reach_expr(r, s->expr);
    reach_stmt(r, s->body);
    reach_stmt(r, s->else_body);
    break;
  case CS_FOR:
    reach_stmt(r, s->list);
    reach_expr(r, s->expr);
    if (s->else_body) {
      reach_expr(r, s->else_body->expr);
    }
    reach_stmt(r, s->body);
    break;
  case CS_LABEL:
  case CS_CASE:
  case CS_DEFAULT:
    reach_stmt(r, s->body);
    break;
  default:
    break;
  }
}

/* Roots: external functions, the module initializer, main, the runtime hooks
   the lowering finds by name and every file-scope initializer. An unreached
   function is dropped as if never defined: no ID, slot, closure or body. */
static void drop_unreachable(C99 *c) {
  Reach r = {.c = c};
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (!fn->is_static || fn == c->initializer || !strcmp(fn->name, "main") ||
        !strcmp(fn->name, "__c_run_exit_handlers") ||
        !strcmp(fn->name, "__zxv_c_setjmp")) {
      reach_function(&r, fn);
    }
  }
  for (CVar *var = c->file_scope->vars; var; var = var->next) {
    if (var->type->kind != C_FUNCTION) {
      reach_expr(&r, var->init);
    }
  }
  while (r.count) {
    reach_stmt(&r, r.pending[--r.count]->body);
  }
  free(r.pending);
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && !fn->reached) {
      fn->defined = 0;
    }
  }
}

void c99_prepare(C99 *c) {
  ZxProgram *p = &c->frontend->runtime->program;
  drop_unreachable(c);
  for (CVar *var = c->file_scope->vars; var; var = var->next) {
    if (var->type->kind == C_FUNCTION || (var->storage != 1 && var->storage != 2)) {
      continue;
    }
    if (var->storage == 2) {
      link_data(c, var);
    }
    if (var->defined && (!var->definition || var->definition == var)) {
      c->file_static_bytes = static_place_var(c, c->file_static_bytes, var);
    }
  }
  c->function_base = p->function_count;
  c->function_count = HELPER_COUNT;
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined) {
      fn->slot = SLOT_HELPERS + (int)c->function_count;
      fn->index = (int)(c->function_base + c->function_count++);
      if (!fn->is_static) {
        linked_function(c, fn->name, fn->type, NULL);
      }
    }
  }
  /* The initializer follows the functions, then the static base accessor. */
  uint32_t first = c->function_base + c->function_count + 2;
  p->function_count += c->function_count + 2 + typed_functions(c, first);
  p->functions = resize_array(p->functions, p->function_count, sizeof *p->functions);
}

static void c99_exports(C99 *c, CModule *mod);

void c99_lower(C99 *c) {
  Frontend *f = c->frontend;
  SourceModule *m = c->module;
  ZxProgram *p = &f->runtime->program;
  ZxModule *zm = &p->modules[m->index];
  CModule cm = {.frontend = f,
                .module = m,
                .c = c,
                .program = p,
                .zm = zm,
                .static_bytes = c->file_static_bytes};
  CModule *mod = &cm;
  mod->shared_module = (uint32_t)m->index;
  for (SourceModule *unit = f->modules; unit; unit = unit->next) {
    if (!unit->c99) {
      continue;
    }
    if ((uint32_t)unit->index < mod->shared_module) {
      mod->shared_module = (uint32_t)unit->index;
    }
    C99 *parsed = unit->c99;
    for (CVar *v = parsed->file_scope->vars; v; v = v->next) {
      if (!strcmp(v->name, "__c_run_exit_handlers") && v->function) {
        mod->exit_handlers = v->function;
      }
      if (!strcmp(v->name, "__zxv_c_setjmp")) {
        mod->nonlocal_jumps = 1;
      }
    }
  }
  /* Statics first: file-scope storage and every string literal in bodies. */
  for (CVar *var = c->file_scope->vars; var; var = var->next) {
    if (var->slot >= 0) {
      static_register_var(mod, var, var->init);
      prescan_expr(mod, var->init);
    }
  }
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && fn->body) {
      prescan_stmt(mod, fn->body);
    }
  }
  uint32_t function_base = c->function_base;
  uint32_t function_count = c->function_count;
  /* Slots: static base, jump state, helpers and one per defined function. */
  mod->slots = SLOT_HELPERS + HELPER_COUNT + (uint32_t)(function_count - HELPER_COUNT);
  for (CExport *binding = c->exports; binding; binding = binding->next) {
    Symbol *s = frontend_find(m->scope, binding->name, 0);
    binding->call->integer = mod->slots++;
    s->slot = (int)binding->call->integer;
  }
  /* A private zero-initialized pointer whose own address never escapes can
   * keep its two components in module slots. Keep the static layout intact
   * for every addressable neighbour, including integer/pointer round trips. */

  for (CStatic *s = mod->statics; s; s = s->next) {
    if (s->var && linear_promotable(s->var)) {
      s->var->pointer_slot = mod->slots++;
    }
  }
  /* The linker reserved the complete function table before lowering. */
  uint32_t index = function_base;
  for (int helper = 0; helper < HELPER_COUNT; helper++, index++) {
    emit_helper(mod, helper, index);
  }
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->typed) {
      emit_linear_body(mod, fn);
      if (fn->typed_index != (uint32_t)fn->index) {
        emit_linear_entry(mod, fn);
      }
    }
  }
  uint32_t init_index = function_base + (uint32_t)function_count;
  /* The initializer can be entered early by another C unit or normally by
   * the loader. Both paths share the same globals and run this body once. */
  InitFn init;
  init.base.name = "__c_init";
  init.base.type = c99_new_type(c, C_FUNCTION);
  init.base.type->base = c99_int_type(C_VOID);
  init.base.params = NULL;
  init.base.body = NULL;
  init.base.line = 1;
  init.base.file = m->path;
  init.base.slot = 0;
  init.base.is_static = 1;
  init.base.defined = 1;
  init.base.index = (int)init_index;
  init.base.next = NULL;
  emit_linear_init(mod, &init.base, init_index);
  emit_linear_static(mod, &init.base, init_index + 1, init_index);
  zm->init = init_index;
  zm->slots = mod->slots;
  zm->types = resize_array(NULL, zm->slots, 1);
  memset(zm->types, 0, zm->slots);
  zm->types[SLOT_STATIC_BLOCK] = ZX01_I32;
  for (CStatic *s = mod->statics; s; s = s->next) {
    if (s->var && s->var->pointer_slot) {
      uint32_t kind = linear_kind(&(Emit){.m = mod}, s->var->type);
      zm->types[s->var->pointer_slot] = kind == ZX01_DYN ? 0 : (unsigned char)kind;
    }
  }
  c99_exports(c, mod);
}

static void c99_exports(C99 *c, CModule *mod) {
  Frontend *f = c->frontend;
  SourceModule *m = c->module;
  ZxModule *zm = mod->zm;
  if (c->exports) {
    for (CFn *fn = c->functions; fn; fn = fn->next) {
      if (fn->defined && !fn->is_static) {
        frontend_find(m->scope, fn->name, 0)->slot = fn->slot;
      }
    }
    frontend_exports(f, m);
    return;
  }
  /* Exports: non-static defined functions. */
  size_t exports = 0;
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && !fn->is_static) {
      exports++;
    }
  }
  zm->exports = resize_array(NULL, exports ? exports : 1, sizeof *zm->exports);
  zm->export_count = 0;
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && !fn->is_static) {
      zm->exports[zm->export_count++] = (ZxExport){
          frontend_name(f, fn->name), (uint32_t)fn->slot, ZX_FUNCTION, UINT32_MAX};
    }
  }
}
