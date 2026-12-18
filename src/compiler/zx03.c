/* Convert the linked frontend IR into the portable, explicitly typed graph.
 * Branches split blocks. Short-lived temporaries cross edges as explicit
 * arguments. Within a block moves are SSA aliases, never copies. */
#include "../zx/encode.h"
#include "../zx/image.h"
#include "../zx/ops03.h"
#include "../zx/lua_ops.h"
#include "word_range.h"
#include <stdlib.h>
#include <string.h>

#define NONE UINT32_MAX

typedef struct {
  uint32_t *words;
  size_t size, capacity;
} Graph;

static uint32_t *reserve(Graph *g, size_t count) {
  if (count > UINT32_MAX / 4 - g->size) {
    zx_error("ZX01 image too large");
  }
  size_t end = g->size + count;
  if (end > g->capacity) {
    size_t capacity = g->capacity ? g->capacity : 512;
    while (capacity < end) {
      capacity = capacity <= UINT32_MAX / 8 ? capacity * 2 : UINT32_MAX / 4;
    }
    g->words = realloc(g->words, capacity * sizeof *g->words);
    if (!g->words) {
      zx_error("out of memory");
    }
    g->capacity = capacity;
  }
  uint32_t *start = g->words + g->size;
  g->size = end;
  return start;
}

static void push(Graph *g, uint32_t x) {
  *reserve(g, 1) = x;
}

static uint32_t *slots(uint32_t n) {
  uint32_t *p = calloc(n ? n : 1, sizeof *p);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

/* A linked C translation unit may need another unit's static storage or
 * function address. Access it through a direct call into its owner. */
typedef struct {
  const ZxProgram *program;
  uint32_t **accessors[2], **bindings, count[2], next;
  Graph operands, scratch;
} Linkage;

static uint32_t accessor(Linkage *link, uint32_t caller, uint32_t owner, uint32_t slot,
                         int set) {
  if (caller == owner) {
    return NONE;
  }
  const ZxModule *m = &link->program->modules[owner];
  if (!set) {
    for (uint32_t j = 0; j < m->export_count; j++) {
      if (m->exports[j].slot == slot) {
        return NONE;
      }
    }
  }
  if (!link->accessors[set][owner]) {
    link->accessors[set][owner] = slots(m->slots);
  }
  uint32_t *entry = &link->accessors[set][owner][slot];
  if (!*entry) {
    link->count[set]++;
    *entry = ++link->next;
  }
  return *entry - 1;
}

typedef struct {
  uint32_t offset, value, hash;
} Expression;

typedef struct {
  Graph *out;
  Linkage *link;
  uint32_t **imports;
  const ZxFunction *fn;
  uint32_t next, nil, *value, *spill, *locals, *captures, *blocks;
  uint32_t *numbers, *cell, *local_numbers, *dirty, *named;
  uint32_t *live, *flow, *uses, *word_inputs, *edge_words;
  uint32_t *unsigned_inputs;
  const uint32_t *unsigned_entry;
  unsigned char *reads;
  const uint32_t *packs;
  size_t width;
  size_t instructions;
  int init, pack;
  Expression *expressions;
  size_t expression_capacity, expression_count, expression_block;
  WordRanges ranges;
  Graph types;
  /* Portable type of the typed SSA value now held by each register, or 0.
     entry_types holds the agreed type of each register at each block entry. */
  unsigned char *typed, *entry_types;
  /* No typed register can be absent: every block entry state starts dynamic. */
  int precise;
} Lower;

/* Facts belong to immutable graph values, never mutable execution slots.
 * Missing entries remain unknown, including dynamic block parameters. */
static uint32_t value_type(const Lower *l, uint32_t id) {
  return id < l->types.size ? l->types.words[id] : 0;
}

static void record_type(Lower *l, uint32_t id, uint32_t type) {
  if (!type || type == V3_DYN) {
    return;
  }
  if (id >= l->types.size) {
    size_t count = (size_t)id + 1 - l->types.size;
    memset(reserve(&l->types, count), 0, count * sizeof(uint32_t));
  }
  l->types.words[id] = type;
}

/* Only reuse immutable SSA operands. A text key is constant even when a call
 * changes its table, but the lookup, any cell reads and the call must run.
 * Compare literal words exactly, including the sign of zero and NaN bits. */
static int reusable(uint32_t op, uint32_t type) {
  switch (op) {
  case V3_CONST:
  case V3_STRING:
  case V3_LITERAL:
  case V3_BOX:
  case V3_BAND:
  case V3_BOR:
  case V3_XOR:
  case V3_SHL:
  case V3_LSHR:
  case V3_ASHR:
  case V3_COMPARE:
    return 1;
  case V3_ADD:
  case V3_SUB:
  case V3_MUL:
  case V3_NEG:
    return type == V3_F64 || type == V3_I32;
  default:
    return 0;
  }
}

static uint32_t lower_word(Lower *l, uint32_t selector, uint32_t left, uint32_t right);

/* Retain every immutable expression in the current block. Evicting hash
 * collisions makes the graph depend on unrelated global text/module IDs. */
static void grow_expressions(Lower *l) {
  if (l->expression_capacity > SIZE_MAX / 2 / sizeof *l->expressions) {
    zx_error("expression table size overflow");
  }
  size_t capacity = l->expression_capacity ? l->expression_capacity * 2 : 128;
  Expression *entries = calloc(capacity, sizeof *entries);
  if (!entries) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < l->expression_capacity; i++) {
    Expression entry = l->expressions[i];
    if (entry.offset > l->instructions) {
      size_t at = entry.hash & (capacity - 1);
      while (entries[at].offset) {
        at = (at + 1) & (capacity - 1);
      }
      entries[at] = entry;
    }
  }
  free(l->expressions);
  l->expressions = entries;
  l->expression_capacity = capacity;
}

static uint32_t instruction(Lower *l, uint32_t op, uint32_t type, size_t n,
                            const uint32_t *words) {
  Graph *g = l->out;
  if (op > UINT8_MAX || type > UINT8_MAX || n > UINT32_MAX / 4 - 2) {
    zx_error("ZX01 instruction too large");
  }
  uint32_t header = zx_instruction_header(op, type, (uint32_t)n);
  size_t prefix = 1 + (n >= UINT16_MAX);
  if (reusable(op, type)) {
    uint32_t hash = op * 31u + type;
    for (size_t i = 0; i < n; i++) {
      hash = (hash ^ words[i]) * 16777619u;
    }
    hash ^= hash >> 16;
    if (l->expression_block != l->instructions) {
      l->expression_block = l->instructions;
      l->expression_count = 0;
    }
    if (!l->expression_capacity || l->expression_count >= l->expression_capacity / 2) {
      grow_expressions(l);
    }
    size_t at = hash & (l->expression_capacity - 1);
    Expression *entry = &l->expressions[at];
    /* Offsets survive graph reallocations. An earlier block's entry is an
     * empty slot here: only this block's definitions dominate the use. */
    while (entry->offset > l->instructions) {
      const uint32_t *prev = g->words + entry->offset;
      if (entry->hash == hash && prev[0] == header && (prefix == 1 || prev[1] == n) &&
          !memcmp(prev + prefix, words, n * sizeof *words)) {
        return entry->value;
      }
      at = (at + 1) & (l->expression_capacity - 1);
      entry = &l->expressions[at];
    }
    *entry = (Expression){(uint32_t)g->size, l->next, hash};
    l->expression_count++;
  }
  if (type == V3_I32) {
    WordFact fact = {l->next, WORD_NUMBER | WORD_UNSIGNED, UINT32_MAX, l->next + 1};
    if (op == V3_CONST) {
      fact.flags |= WORD_CONSTANT | (words[0] <= INT32_MAX ? WORD_SIGNED : 0);
      fact.possible = words[0];
    }
    word_record(&l->ranges, fact);
  } else if (type == V3_F64) {
    word_number(&l->ranges, l->next, op, words);
  } else if (op == V3_BOX) {
    WordFact fact = word_fact(&l->ranges, words[0]);
    fact.id = l->next;
    word_record(&l->ranges, fact);
  } else if (op == V3_INTRINSIC && n == 2 && words[0] == ZX_OP_BUILTIN &&
             words[1] == ZX_BUILTIN_IMUL) {
    word_record(&l->ranges, (WordFact){l->next, WORD_IMUL, UINT32_MAX, 0});
  } else if (op == V3_INTRINSIC && n == 4 && words[0] == ZX_OP_BINARY &&
             words[1] >= 12 && words[1] <= 17) {
    uint32_t value = lower_word(l, words[1], words[2], words[3]);
    if (value != NONE) {
      return value;
    }
  }
  uint32_t known = type;
  if (op == V3_BOX) {
    known = value_type(l, words[0]);
  } else if (op == V3_INTRINSIC && n && type == V3_DYN) {
    known = zx03_intrinsic_type(words[0], n > 1 ? words[1] : 0);
  }
  if (type) {
    record_type(l, l->next, known);
  }
  g->words[l->instructions]++;
  uint32_t *out = reserve(g, n + prefix);
  out[0] = header;
  if (prefix == 2) {
    out[1] = (uint32_t)n;
  }
  if (n) {
    memcpy(out + prefix, words, n * sizeof *words);
  }
  return type ? l->next++ : NONE;
}

#define EMIT(op, type, ...)                                                            \
  instruction(l, V3_##op, V3_##type, sizeof((uint32_t[]){__VA_ARGS__}) / 4,            \
              (uint32_t[]){__VA_ARGS__})

/* Word operations consume bit patterns. Materialize signed interpretation only
 * for a dynamic use. Neither a Number annotation nor a truncating conversion
 * proves a word: the latter may throw on nonfinite or out-of-range operands. */
static int has_bits(WordFact x) {
  return x.bits || (x.flags & WORD_CONSTANT);
}

/* A register whose run-time value is a Number: the f64 pipeline tracks it, or
 * its word fact marks a boxed word (word arithmetic records WORD_NUMBER). */
static int number_operand(const Lower *l, uint32_t reg) {
  if (l->numbers[reg]) {
    return 1;
  }
  if (l->value[reg] == NONE) {
    return 0;
  }
  return word_fact(&l->ranges, l->value[reg]).flags & WORD_NUMBER;
}

static uint32_t word_bits(Lower *l, WordFact x) {
  if (x.bits) {
    return x.bits - 1;
  }
  if (x.flags & WORD_CONSTANT) {
    return EMIT(CONST, I32, x.possible);
  }
  {
    char name[64] = {0};
    ZxValue text = l->link->program->strings[l->fn->name];
    for (size_t c = 0; text.type == ZX_STRING && c < text.heap->length && c < 63; c++) {
      name[c] = (char)text.heap->text[c];
    }
    zx_error("ZX01 missing word proof in %s", name);
  }
}

static uint32_t box_word(Lower *l, uint32_t raw, WordFact result) {
  uint32_t value = raw;
  if (!(result.flags & WORD_UNSIGNED)) {
    value = EMIT(CONVERT, F64, 3, raw);
  }
  result.id = EMIT(BOX, DYN, value);
  result.bits = raw + 1;
  word_record(&l->ranges, result);
  return result.id;
}

static uint32_t lower_word(Lower *l, uint32_t selector, uint32_t left, uint32_t right) {
  WordFact x = word_fact(&l->ranges, left), y = word_fact(&l->ranges, right);
  uint32_t id = l->next;
  WordFact result = {id, 0, UINT32_MAX, 0};
  uint32_t alias = word_binary(x, y, selector, &result);
  if (alias != id) {
    return alias;
  }
  if (!has_bits(x) || !has_bits(y)) {
    word_record(&l->ranges, result);
    return NONE;
  }
  const uint32_t operations[] = {V3_BAND, V3_BOR, V3_XOR, V3_SHL, V3_ASHR, V3_LSHR};
  uint32_t a = word_bits(l, x), b = word_bits(l, y);
  uint32_t raw =
      selector == 17 && (y.flags & WORD_CONSTANT) && !(y.possible & 31)
          ? a
          : instruction(l, operations[selector - 12], V3_I32, 2, (uint32_t[]){a, b});
  return box_word(l, raw, result);
}

static int word_bit(const uint32_t *row, uint32_t reg) {
  return !!(row[reg / 32] & (1u << (reg % 32)));
}

/* Private spill loads and dynamic parameters get fresh SSA identities.
 * A proven unsigned Number can skip >>> 0 even without an i32 definition. */
static void unsigned_input(Lower *l, uint32_t reg) {
  if (l->unsigned_entry && word_bit(l->unsigned_entry, reg)) {
    word_record(&l->ranges,
                (WordFact){l->value[reg], WORD_NUMBER | WORD_UNSIGNED, UINT32_MAX, 0});
  }
}

static uint32_t read_value(Lower *l, uint32_t reg) {
  if (reg >= l->fn->registers) {
    zx_error("ZX01 bad input register");
  }
  if (l->typed[reg]) {
    if (l->typed[reg] != V3_F64 && l->typed[reg] != V3_BOOL &&
        l->typed[reg] != V3_I32) {
      zx_error("ZX01 typed register %u used as a dynamic value", reg);
    }
    return EMIT(BOX, DYN, l->value[reg]);
  }
  /* A Lua debug hook or a nested call can modify a named local. Its cell
   * remains authoritative even for two reads in the same basic block. */
  if (l->named[reg]) {
    return EMIT(GET, DYN, l->spill[reg]);
  }
  if (l->value[reg] == NONE && l->numbers[reg]) {
    l->value[reg] = EMIT(BOX, DYN, l->numbers[reg] - 1);
  }
  if (l->value[reg] == NONE) {
    if (l->spill[reg] == NONE) {
      zx_error("ZX01 missing incoming value");
    }
    l->value[reg] = EMIT(GET, DYN, l->spill[reg]);
    unsigned_input(l, reg);
  }
  return l->value[reg];
}

/* A proved f64 needs a dynamic alias only at a dynamic use. For registers
   that escape the block, create it at the definition so it dominates every
   successor. This also keeps cells and debug hooks fully materialized. */
static void write_value(Lower *l, uint32_t reg, uint32_t id) {
  l->typed[reg] = 0;
  if (id == NONE && (l->spill[reg] != NONE || l->flow[reg])) {
    id = EMIT(BOX, DYN, l->numbers[reg] - 1);
  }
  if (l->named[reg]) {
    l->numbers[reg] = 0;
    EMIT(SET, VOID, l->spill[reg], id);
    return;
  }
  l->value[reg] = id;
  l->dirty[reg] = 1;
}

static uint32_t slot_type(const Lower *l, uint32_t module, uint32_t slot) {
  const ZxModule *m = &l->link->program->modules[module];
  return m->types && m->types[slot] ? m->types[slot] : V3_DYN;
}

/* The typed type of a parameter, from a compiler tag or a decoded image's
   signature, else zero. */
static uint32_t typed_parameter(const ZxFunction *fn, uint32_t k) {
  if (zx03_typed_tag(fn->parameters[k])) {
    return fn->parameters[k] & ~ZX03_TYPED_TAG;
  }
  uint32_t type = fn->signature ? fn->signature[k] : 0;
  return type == V3_I32 || type == V3_I64 || type == V3_F32 ? type : 0;
}

static uint32_t typed_result(const ZxFunction *fn) {
  uint32_t type = fn->signature ? fn->signature[fn->arity] : 0;
  return zx03_typed_tag(fn->result) ? fn->result & ~ZX03_TYPED_TAG
         : type == V3_I32 || type == V3_I64 || type == V3_F32 ? type
                                                              : V3_DYN;
}

/* A typed value is never boxed to cross a block. Only the operation that
   produced it may consume it, through an explicit conversion if needed. */
static uint32_t read_typed(Lower *l, uint32_t reg, uint32_t type) {
  if (reg >= l->fn->registers) {
    zx_error("ZX01 bad input register");
  }
  if (l->typed[reg] == type) {
    return l->value[reg];
  }
  if (type == V3_F64 && !l->typed[reg] && l->numbers[reg]) {
    return l->numbers[reg] - 1;
  }
  if ((type == V3_BOOL || type == V3_F64) && !l->typed[reg]) {
    /* A decoded image carries booleans and Numbers as dynamic values. */
    uint32_t boxed = read_value(l, reg);
    return type == V3_BOOL ? EMIT(UNBOX, BOOL, boxed) : EMIT(UNBOX, F64, boxed);
  }
  if (type == V3_I32 && !l->typed[reg]) {
    /* A decoded image carries i32 values as proven words or constants. */
    WordFact x =
        l->numbers[reg] ? word_fact(&l->ranges, l->numbers[reg] - 1) : (WordFact){0};
    if (!has_bits(x)) {
      x = word_fact(&l->ranges, read_value(l, reg));
    }
    if (has_bits(x)) {
      return word_bits(l, x);
    }
  }
  {
    char name[64] = {0};
    ZxValue text = l->link->program->strings[l->fn->name];
    for (size_t c = 0; text.type == ZX_STRING && c < text.heap->length && c < 63; c++) {
      name[c] = (char)text.heap->text[c];
    }
    zx_error("ZX01 register %u in %s holds type %u, not %u", reg, name, l->typed[reg],
             type);
  }
}

/* An i32 word operand: a typed register or a proven dynamic word. */
static uint32_t word_operand(Lower *l, uint32_t reg) {
  return l->typed[reg] == V3_I32 ? l->value[reg] : read_typed(l, reg, V3_I32);
}

static int word_proven(Lower *l, uint32_t reg) {
  if (l->typed[reg]) {
    return 0;
  }
  if (l->numbers[reg] && has_bits(word_fact(&l->ranges, l->numbers[reg] - 1))) {
    return 1;
  }
  return (l->value[reg] != NONE || l->spill[reg] != NONE) &&
         has_bits(word_fact(&l->ranges, read_value(l, reg)));
}

/* A typed f64 also serves dynamic Number operations without a box. */
static void write_typed(Lower *l, uint32_t reg, uint32_t id, uint32_t type) {
  l->value[reg] = id;
  l->typed[reg] = (unsigned char)type;
  l->numbers[reg] = type == V3_F64 ? id + 1 : 0;
  l->dirty[reg] = 1;
}

/* Only the last definition that actually reaches a successor needs a store.
 * Spill cells are private compiler temporaries and never escape to closures. */
static void flush_values(Lower *l, uint32_t first, uint32_t second) {
  const uint32_t *a = l->live + l->width * first, *b = l->live + l->width * second;
  for (uint32_t i = 0; i < l->fn->registers; i++) {
    if (!l->flow[i] && l->dirty[i] && ((a[i / 32] | b[i / 32]) & (1u << (i % 32)))) {
      uint32_t value = l->typed[i] ? read_value(l, i) : l->value[i];
      EMIT(SET, VOID, l->spill[i], value);
    }
  }
}

static int ends_block(uint32_t op) {
  return op == ZX_OP_BRANCH || op == ZX_OP_JUMP || op == ZX_OP_THROW ||
         op == ZX_OP_RETURN || op == ZX_OP_LUA_TAILCALL;
}

enum { FLOW_ARGUMENT = 1, FLOW_SHARED };

#include "word_flow.h"
#include "value_flow.h"

/* Row zero is the empty set for an absent successor. */
static void live_successors(const Lower *l, uint32_t last, const uint32_t **first,
                            const uint32_t **second) {
  const ZxInstruction *op = &l->fn->code[last];
  uint32_t next = 0, other = 0;
  if (op->op == ZX_OP_JUMP) {
    next = l->blocks[op->args[0]];
  } else if (op->op == ZX_OP_BRANCH) {
    next = l->blocks[last + 1];
    other = l->blocks[op->args[1]];
  } else if (!ends_block(op->op)) {
    next = l->blocks[last + 1];
  }
  *first = l->live + next * l->width;
  *second = l->live + other * l->width;
}

/* The portable type an instruction gives its destination register: V3_DYN
   for a dynamic value, or 0 where the register keeps no value. */
static uint32_t defined_type(const Lower *l, const ZxInstruction *op,
                             const unsigned char *state) {
  const ZxFunction *f = l->fn;
  const uint32_t *a = op->args;
  switch (op->op) {
  case ZX_OP_TYPED:
  case ZX_OP_TYPED_CONST:
  case ZX_OP_TYPED_UNBOX:
    return a[1];
  case ZX_OP_TYPED_COMPARE:
    return V3_BOOL;
  case ZX_OP_TYPED_CONVERT:
    return a[3];
  case ZX_OP_TYPED_LOAD:
    return zx03_load_type(a[1]);
  case ZX_OP_GLOBAL_GET:
    return slot_type(l, a[1], a[2]);
  case ZX_OP_TYPED_MEMORY: {
    uint32_t types[3], result;
    zx03_memory_shape(a[1], types, &result);
    return result;
  }
  case ZX_OP_TYPED_SELECT:
    return state[a[2]];
  case ZX_OP_MOVE:
    return state[a[1]];
  case ZX_OP_LOCAL_GET:
  case ZX_OP_I32_ARGUMENT:
  case ZX_OP_TYPED_ARGUMENT:
  case ZX_OP_ARGUMENT:
    return !l->pack && a[1] < f->arity && typed_parameter(f, a[1])
               ? typed_parameter(f, a[1])
               : V3_DYN;
  case ZX_OP_DIRECT: {
    uint32_t type = typed_result(&l->link->program->functions[a[1]]);
    return type ? type : 0;
  }
  default:
    return l->precise ? inferred_type(l, op, state) : V3_DYN;
  }
}

static int defines_register(uint32_t code) {
  return !ends_block(code) && !zx03_setter(code) && code != ZX_OP_LINE &&
         code != ZX_OP_TYPED_STORE && code != ZX_OP_LOCAL_SET &&
         code != ZX_OP_LOCAL_NEW && code != ZX_OP_CAPTURE_SET &&
         code != ZX_OP_GLOBAL_SET && code != ZX_OP_LUA_DEBUG_INFO &&
         code != ZX_OP_LUA_DEBUG_SCOPE && code != ZX_OP_CLEAR;
}

/* Agree on the type each register holds at every block entry. A register
   absent on one path takes the other path's type. A register typed on entry
   travels as a block parameter, never in a cell, so it is never boxed. */
static void typed_flow(Lower *l, uint32_t count, const uint32_t *end) {
  const ZxFunction *f = l->fn;
  size_t width = f->registers;
  int any = 0, numbers = 0;
  l->precise = 1;
  for (uint32_t i = 0; i < f->length; ++i) {
    const ZxInstruction *op = &f->code[i];
    /* A declared unbox yields the same register a typed parameter starts
       with, so it keeps the function precise; word-level typed ops
       demote it. */
    int unbox = op->op == ZX_OP_TYPED_UNBOX &&
                (op->args[1] == V3_F64 || op->args[1] == V3_BOOL);
    int typed = (op->op >= ZX_OP_TYPED && op->op <= ZX_OP_TYPED_MEMORY && !unbox) ||
                op->op == ZX_OP_I32 || op->op == ZX_OP_I32_ARGUMENT ||
                op->op == ZX_OP_TYPED_ARGUMENT ||
                (op->op == ZX_OP_LOCAL_GET && zx03_scalar(defined_type(l, op, NULL))) ||
                (op->op == ZX_OP_GLOBAL_GET &&
                 zx03_scalar(slot_type(l, op->args[1], op->args[2])));
    l->precise &= !typed;
    any |= typed || (op->op == ZX_OP_DIRECT && zx03_scalar(defined_type(l, op, NULL)));
    numbers |=
        op->op == ZX_OP_NUMBER || op->op == ZX_OP_BOOLEAN || op->op == ZX_OP_ARGUMENT;
  }
  /* Dynamic-language bodies prove f64 and bool values from their own
     operations. A register undefined on some path is dynamic there. */
  if (!any && !(l->precise && numbers)) {
    l->precise = 0;
    return;
  }
  uint32_t *start = slots(count + 1), *queue = slots(count + 1);
  for (uint32_t i = 0; i < f->length; ++i) {
    if (l->blocks[i] && l->blocks[i] != NONE) {
      start[l->blocks[i]] = i;
    }
  }
  unsigned char *in = calloc((count + 1) * width + 1, 1);
  unsigned char *state = calloc(width + 1, 1);
  unsigned char *seen = calloc(count + 1, 1);
  if (!in || !state || !seen) {
    zx_error("out of memory");
  }
  if (l->precise) {
    memset(in + width, 0xff, width);
  }
  uint32_t head = 0, tail = 0;
  queue[tail++] = 1;
  seen[1] = 2;
  int typed = 0;
  while (head != tail) {
    uint32_t b = queue[head];
    head = head + 1 == count + 1 ? 0 : head + 1;
    seen[b] = 1;
    memcpy(state, in + b * width, width);
    for (uint32_t pc = start[b]; pc <= end[b]; ++pc) {
      const ZxInstruction *op = &f->code[pc];
      if (op->op == ZX_OP_CLEAR) {
        memset(state + op->args[0], l->precise ? 0xff : 0, op->args[1]);
      } else if (defines_register(op->op)) {
        uint32_t type = l->named[op->args[0]] ? V3_DYN : defined_type(l, op, state);
        typed |= zx03_scalar(type);
        state[op->args[0]] = (unsigned char)type;
      }
    }
    const ZxInstruction *last = &f->code[end[b]];
    uint32_t next[2] = {0, 0};
    if (last->op == ZX_OP_JUMP) {
      next[0] = l->blocks[last->args[0]];
    } else if (last->op == ZX_OP_BRANCH) {
      next[0] = l->blocks[end[b] + 1];
      next[1] = l->blocks[last->args[1]];
    } else if (!ends_block(last->op)) {
      next[0] = l->blocks[end[b] + 1];
    }
    for (int k = 0; k < 2; ++k) {
      uint32_t t = next[k];
      if (!t) {
        continue;
      }
      unsigned char *target = in + t * width;
      int changed = !seen[t];
      for (size_t r = 0; r < width; ++r) {
        unsigned char merged = !seen[t] || !target[r]               ? state[r]
                               : !state[r] || state[r] == target[r] ? target[r]
                                                                    : 0xff;
        changed |= merged != target[r];
        target[r] = merged;
      }
      if (changed && seen[t] != 2) {
        seen[t] = 2;
        queue[tail] = t;
        tail = tail + 1 == count + 1 ? 0 : tail + 1;
      }
    }
  }
  free(state);
  free(seen);
  free(start);
  free(queue);
  if (!typed) {
    free(in);
    return;
  }
  for (uint32_t b = 1; b <= count; ++b) {
    for (uint32_t r = 0; r < f->registers; ++r) {
      unsigned char *type = in + b * width + r;
      if (*type == 0xff) {
        *type = V3_DYN;
      }
      if (zx03_scalar(*type) && word_bit(l->live + b * l->width, r) &&
          l->flow[r] != FLOW_SHARED) {
        l->flow[r] = FLOW_ARGUMENT;
        l->spill[r] = NONE;
      }
    }
  }
  l->entry_types = in;
}

static uint32_t typed_input(const Lower *l, uint32_t block, uint32_t reg) {
  if (!l->entry_types || !block) {
    return 0;
  }
  uint32_t type = l->entry_types[(size_t)block * l->fn->registers + reg];
  return zx03_scalar(type) ? type : 0;
}

static uint32_t typed_zero(Lower *l, uint32_t type) {
  uint32_t words[2] = {0, 0};
  return instruction(l, V3_CONST, type, type == V3_I64 || type == V3_F64 ? 2 : 1,
                     words);
}

/* Mark reads preceding a definition and return the final PC of each block. */
static uint32_t *analyze(Lower *l) {
  const ZxFunction *f = l->fn;
  uint32_t *seen = slots(f->registers), *queue = slots(f->length);
  /* Count reads of each definition separately within a block. The frontend
   * recycles temporary register numbers between statements. */
  l->reads = calloc(f->length, 1);
  if (!l->reads) {
    zx_error("out of memory");
  }
  uint32_t tail = 1;
  l->blocks[0] = 1;
  for (uint32_t i = 0; i < tail; i++) {
    uint32_t pc = queue[i];
    const ZxInstruction *op = &f->code[pc];
    uint32_t targets[2] = {pc + 1, 0};
    int n = ends_block(op->op) ? 0 : 1;
    if (op->op == ZX_OP_BRANCH) {
      targets[1] = op->args[1];
      n = 2;
    }
    if (op->op == ZX_OP_JUMP) {
      targets[0] = op->args[0];
      n = 1;
    }
    for (int t = 0; t < n; t++) {
      uint32_t next = targets[t];
      if (next >= f->length) {
        zx_error("ZX01 invalid branch");
      }
      if (!l->blocks[next]) {
        queue[tail++] = next;
      }
      int split = ends_block(op->op) || op->op == ZX_OP_CLEAR;
      if (!l->blocks[next] || split) {
        l->blocks[next] = split ? 1 : NONE;
      }
    }
  }
  free(queue);
  uint32_t count = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    if (l->blocks[i] == 1) {
      l->blocks[i] = ++count;
    }
  }
  l->width = ((size_t)f->registers + 31) / 32;
  if (l->width > UINT32_MAX / (count + 1)) {
    zx_error("ZX01 liveness graph too large");
  }
  l->live = slots((count + 1) * l->width);
  uint32_t *defined = slots((count + 1) * l->width), *end = slots(count + 1);
  uint32_t block = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    if (!l->blocks[i]) {
      continue;
    }
    if (l->blocks[i] != NONE) {
      block = l->blocks[i];
    }
    end[block] = i;
    uint32_t *live = l->live + block * l->width, *defs = defined + block * l->width;
    const ZxInstruction *op = &f->code[i];
    uint32_t *a = op->args, code = op->op;
    /* Track the last defining block in locals[] until emission. A private
       local can use its latest SSA value when every read follows a write
       in the same block. A value set only in the first block also dominates
       all later blocks. Captures and debugger bindings require real cells. */
    if (code == ZX_OP_LOCAL_SET || code == ZX_OP_LOCAL_NEW) {
      uint32_t slot = a[0];
      if (slot >= f->locals) {
        zx_error("ZX01 invalid local write");
      }
      if (slot < f->arity || (l->locals[slot] == 1 && block != 1)) {
        l->cell[slot] = 1;
      }
      l->locals[slot] = block;
    } else if (code == ZX_OP_CELL_LOCAL || code == ZX_OP_LOCAL_GET) {
      uint32_t slot = a[1];
      if (slot >= f->locals) {
        zx_error("ZX01 invalid local read");
      }
      if (code == ZX_OP_CELL_LOCAL ||
          (slot >= f->arity && l->locals[slot] != block && l->locals[slot] != 1)) {
        l->cell[slot] = 1;
      }
    }
    const char *roles = zx03_roles(code);
    int dest = 1;
#define READ(r)                                                                        \
  do {                                                                                 \
    uint32_t reg = (r);                                                                \
    if (reg >= f->registers)                                                           \
      zx_error("ZX01 invalid register");                                               \
    if (l->uses[reg] < 2)                                                              \
      l->uses[reg]++;                                                                  \
    if (seen[reg] == block && l->reads[l->dirty[reg]] < 2) {                           \
      l->reads[l->dirty[reg]]++;                                                       \
    }                                                                                  \
    if (seen[reg] != block) {                                                          \
      live[reg / 32] |= 1u << (reg % 32);                                              \
      l->spill[reg] = 0;                                                               \
    }                                                                                  \
  } while (0)
    if (roles) {
      dest = !zx03_setter(code);
      for (uint32_t k = dest; k < op->count; k++) {
        if (zx03_role(code, roles, k - dest) == 'v') {
          READ(a[k]);
        }
      }
    } else {
      switch (code) {
      case ZX_OP_RETURN:
      case ZX_OP_THROW:
      case ZX_OP_BRANCH:
        READ(a[0]);
        dest = 0;
        break;
      case ZX_OP_LOCAL_NEW:
      case ZX_OP_LOCAL_SET:
      case ZX_OP_CAPTURE_SET:
        READ(a[1]);
        dest = 0;
        break;
      case ZX_OP_GLOBAL_SET:
        READ(a[2]);
        dest = 0;
        break;
      case ZX_OP_LUA_TAILCALL:
        dest = 0;
        /* fall through */
      case ZX_OP_CLOSURE:
      case ZX_OP_DIRECT:
        for (uint32_t k = 2; k < op->count; k++) {
          READ(a[k]);
        }
        break;
      case ZX_OP_I32:
      case ZX_OP_TYPED:
      case ZX_OP_TYPED_COMPARE:
        READ(a[3]);
        READ(a[4]);
        break;
      case ZX_OP_TYPED_CONVERT:
        READ(a[4]);
        break;
      case ZX_OP_TYPED_SELECT:
        READ(a[1]);
        READ(a[2]);
        READ(a[3]);
        break;
      case ZX_OP_TYPED_UNBOX:
      case ZX_OP_TYPED_LOAD:
        READ(a[2]);
        break;
      case ZX_OP_TYPED_STORE:
        READ(a[1]);
        READ(a[2]);
        dest = 0;
        break;
      case ZX_OP_TYPED_MEMORY:
        READ(a[2]);
        READ(a[3]);
        READ(a[4]);
        break;
      case ZX_OP_TYPED_CONST:
        break;
      case ZX_OP_MOVE:
        READ(a[1]);
        break;
      case ZX_OP_CLEAR:
        if (a[0] > f->registers || a[1] > f->registers - a[0]) {
          zx_error("ZX01 invalid clear range");
        }
        for (uint32_t j = 0; j < a[1]; j++) {
          uint32_t reg = a[0] + j;
          seen[reg] = block;
          l->dirty[reg] = i;
          defs[reg / 32] |= 1u << (reg % 32);
        }
        dest = 0;
        break;
      case ZX_OP_LINE:
      case ZX_OP_LUA_DEBUG_INFO:
        dest = 0;
        break;
      case ZX_OP_LUA_DEBUG_SCOPE:
        for (uint32_t k = 3; k < op->count; k += 2) {
          if (a[k] & 1) {
            uint32_t slot = a[k] >> 1;
            if (slot >= f->locals) {
              zx_error("ZX01 invalid debug local");
            }
            l->cell[slot] = 1;
          } else {
            uint32_t slot = a[k] >> 1;
            if (slot >= f->registers) {
              zx_error("ZX01 invalid debug register");
            }
            l->named[slot] = 1;
            l->spill[slot] = 0;
          }
        }
        dest = 0;
        break;
      case ZX_OP_JUMP:
        dest = 0;
        break;
      }
    }
#undef READ
    if (dest && op->count && a[0] < f->registers) {
      seen[a[0]] = block;
      l->dirty[a[0]] = i;
      defs[a[0] / 32] |= 1u << (a[0] % 32);
    }
  }
  /* Backward fixed point, including loop-carried values. Row zero represents
   * an absent successor and is always empty. */
  int changed;
  do {
    changed = 0;
    for (uint32_t b = count; b > 0; b--) {
      const uint32_t *first, *second;
      live_successors(l, end[b], &first, &second);
      for (size_t w = 0; w < l->width; w++) {
        size_t at = b * l->width + w;
        uint32_t incoming = (first[w] | second[w]) & ~defined[at];
        if (incoming & ~l->live[at]) {
          l->live[at] |= incoming;
          changed = 1;
        }
      }
    }
  } while (changed);
  /* Repeating a long-lived value on every edge can dwarf the program.
     Keep those in promoted frame slots. A debugger-visible binding always
     retains its cell, even when only one successor reads it. */
  for (uint32_t i = 0; i < f->registers; i++) {
    if (l->named[i] || l->spill[i] == NONE) {
      continue;
    }
    unsigned uses = 0, defs = 0, first = NONE;
    for (uint32_t b = 1; b <= count; b++) {
      size_t at = b * l->width + i / 32;
      uint32_t mask = 1u << (i % 32);
      defs += !!(defined[at] & mask);
      if (l->live[at] & mask) {
        if (!uses) {
          first = b;
        }
        uses++;
      }
      if (defs > 1 && uses > 4) {
        break;
      }
    }
    /* A live range starting after its only defining block cannot be
       reached by any path bypassing the definition. Such a path would
       propagate liveness back to entry. Reuse the outgoing SSA value
       and any numeric proof instead of threading it through every edge. */
    if (uses > 1 && defs == 1 && seen[i] < first) {
      l->flow[i] = FLOW_SHARED;
      l->spill[i] = NONE;
    } else if (uses && uses <= 4) {
      l->flow[i] = FLOW_ARGUMENT;
      l->spill[i] = NONE;
    }
  }
  typed_flow(l, count, end);
  free(defined);
  word_flow(l, count, end);
  free(seen);
  push(l->out, count + 1);
  return end;
}

static uint32_t parameter(const ZxFunction *fn, uint32_t k) {
  if (fn->result == ZX_RESULT_PACK || !fn->arity) {
    return V3_DYN;
  }
  if (typed_parameter(fn, k)) {
    return typed_parameter(fn, k);
  }
  switch (fn->parameters[k]) {
  case ZX_NUMBER:
    return V3_F64;
  case ZX_BOOLEAN:
    return V3_BOOL;
  case ZX_STRING:
    return V3_TEXT;
  case ZX_FUNCTION:
    return V3_FN;
  case ZX_ARRAY:
    return V3_ARRAY;
  case ZX_OBJECT:
    return V3_OBJECT;
  case ZX_NULL:
    return V3_NULL_VALUE;
  case 255:
    return V3_DYN;
  default:
    zx_error("ZX01 unsupported argument type %u", fn->parameters[k]);
    return 0;
  }
}

static void start_block(Lower *l, uint32_t params) {
  push(l->out, params);
  for (uint32_t i = 0; i < params; i++) {
    push(l->out, parameter(l->fn, i));
  }
  l->instructions = l->out->size;
  push(l->out, 0);
}

static int block_input(const Lower *l, uint32_t block, uint32_t reg) {
  return l->flow[reg] == FLOW_ARGUMENT &&
         (l->live[block * l->width + reg / 32] & (1u << (reg % 32)));
}

static void flow_block(Lower *l, uint32_t block) {
  if (l->unsigned_inputs) {
    l->unsigned_entry = l->unsigned_inputs + block * l->width;
  }
  Graph *g = l->out;
  size_t count = g->size;
  push(g, 0);
  for (uint32_t i = 0; i < l->fn->registers; i++) {
    if (block > 1 && l->flow[i] == FLOW_SHARED) {
      continue;
    }
    l->numbers[i] = l->dirty[i] = 0;
    l->typed[i] = 0;
    l->value[i] = NONE;
    if (block_input(l, block, i)) {
      uint32_t type = typed_input(l, block, i);
      g->words[count]++;
      push(g, type ? type : word_input(l, block, i) ? V3_I32 : V3_DYN);
      l->value[i] = l->next++;
      if (type) {
        l->typed[i] = (unsigned char)type;
        l->numbers[i] = type == V3_F64 ? l->value[i] + 1 : 0;
        record_type(l, l->value[i], type);
      }
    }
  }
  l->instructions = g->size;
  push(g, 0);
  if (l->word_inputs) {
    for (uint32_t i = 0; i < l->fn->registers; ++i) {
      if (!block_input(l, block, i) || l->typed[i]) {
        continue;
      }
      if (word_input(l, block, i)) {
        uint32_t raw = l->value[i];
        l->value[i] =
            box_word(l, raw, (WordFact){0, WORD_NUMBER | WORD_UNSIGNED, UINT32_MAX, 0});
      } else {
        unsigned_input(l, i);
      }
    }
  }
}

static void flow_edge(Lower *l, uint32_t target, int entry) {
  Graph *g = l->out;
  push(g, target);
  size_t count = g->size;
  push(g, 0);
  for (uint32_t i = 0; i < l->fn->registers; i++) {
    if (block_input(l, target, i)) {
      uint32_t type = typed_input(l, target, i), id;
      if (type) {
        id = !entry && l->typed[i] == type ? l->value[i] : l->edge_words[i];
      } else {
        id = entry                                     ? l->nil
             : l->typed[i] || word_input(l, target, i) ? l->edge_words[i]
                                                       : l->value[i];
      }
      if (id == NONE) {
        zx_error("ZX01 missing outgoing value");
      }
      g->words[count]++;
      push(g, id);
    }
  }
}

static void transfer(Lower *l, uint32_t op, uint32_t cond, uint32_t first,
                     uint32_t second, int entry) {
  /* Materialize constants before opening the terminator operand vector. */
  if (l->word_inputs && !entry) {
    for (uint32_t i = 0; i < l->fn->registers; ++i) {
      if (l->flow[i] == FLOW_ARGUMENT && !l->typed[i] &&
          ((!typed_input(l, first, i) && word_input(l, first, i)) ||
           (!typed_input(l, second, i) && word_input(l, second, i)))) {
        l->edge_words[i] = word_bits(l, word_fact(&l->ranges, l->value[i]));
      }
    }
  }
  /* A typed parameter absent on this path starts at zero. A typed value
     reaching a dynamic parameter boxes once, before the edge vectors. */
  for (uint32_t i = 0; i < l->fn->registers; ++i) {
    if (l->flow[i] != FLOW_ARGUMENT) {
      continue;
    }
    const uint32_t targets[2] = {first, second};
    for (int k = 0; k < 2; ++k) {
      if (!block_input(l, targets[k], i)) {
        continue;
      }
      uint32_t type = typed_input(l, targets[k], i);
      if (type && !entry && l->typed[i] && l->typed[i] != type) {
        zx_error("ZX01 register %u enters a block as %u and %u", i, l->typed[i], type);
      }
      if (type == V3_F64 && !entry && !l->typed[i] && l->numbers[i]) {
        l->edge_words[i] = l->numbers[i] - 1;
      } else if (type && (entry || l->typed[i] != type)) {
        if (l->precise && !entry) {
          zx_error("ZX01 register %u enters a block as %u without that value", i, type);
        }
        l->edge_words[i] = typed_zero(l, type);
      } else if (!type && !entry && l->typed[i]) {
        l->edge_words[i] = read_value(l, i);
      }
    }
  }
  Graph *g = l->out;
  g->words[l->instructions]++;
  size_t count = g->size;
  push(g, 0);
  if (op == V3_BRANCH) {
    push(g, cond);
  }
  flow_edge(l, first, entry);
  if (op == V3_BRANCH) {
    flow_edge(l, second, entry);
  }
  uint32_t n = (uint32_t)(g->size - count - 1);
  if (n >= UINT16_MAX) {
    reserve(g, 1);
    memmove(g->words + count + 2, g->words + count + 1, n * sizeof(uint32_t));
    g->words[count + 1] = n;
  }
  g->words[count] = zx_instruction_header(op, V3_VOID, n);
}

/* read_value may emit loads and relocate the output graph while assembling
 * an instruction. Keep its operands in a separate reusable buffer. */
static uint32_t *operands(Lower *l, size_t n) {
  Graph *args = &l->link->operands;
  args->size = 0;
  return reserve(args, n);
}

/* A decoded DIRECT already names its target. A single-use closure followed
 * by a call can use the same typed operation without allocating a closure. */
/* The i32 or f32 type of a register that converts exactly to a Number. */
static uint32_t number_source(const Lower *l, uint32_t reg) {
  uint32_t type = l->typed[reg]           ? l->typed[reg]
                  : l->value[reg] == NONE ? 0
                                          : value_type(l, l->value[reg]);
  return type == V3_I32 || type == V3_F32 ? type : 0;
}

static uint32_t direct_call(Lower *l, uint32_t id, const ZxInstruction *call) {
  const ZxProgram *p = l->link->program;
  if (id >= p->function_count || l->packs[id]) {
    return NONE;
  }
  const ZxFunction *target = &p->functions[id];
  if (target->captures || target->result == ZX_RESULT_ASYNC ||
      p->modules[target->module].init == id || call->count != target->arity + 2) {
    return NONE;
  }
  for (uint32_t k = 0; k < target->arity; k++) {
    uint32_t type = parameter(target, k);
    uint32_t reg = call->args[k + 2];
    if (typed_parameter(target, k)
            ? l->typed[reg] != type && !(type == V3_I32 && word_proven(l, reg))
            : type != V3_DYN && (type != V3_F64 || !l->numbers[reg]) &&
                  value_type(l, l->value[reg]) != type &&
                  !(type == V3_F64 && number_source(l, reg))) {
      return NONE;
    }
  }
  uint32_t *args = operands(l, (size_t)target->arity + 1);
  args[0] = id;
  for (uint32_t k = 0; k < target->arity; k++) {
    uint32_t arg = call->args[k + 2];
    uint32_t type = parameter(target, k);
    if (typed_parameter(target, k)) {
      args[k + 1] = read_typed(l, arg, type);
    } else if (type == V3_DYN) {
      args[k + 1] = read_value(l, arg);
    } else if (type == V3_F64 && l->numbers[arg]) {
      args[k + 1] = l->numbers[arg] - 1;
    } else if (type == V3_F64 && number_source(l, arg)) {
      /* A decoded parameter takes i32 and f32 values as their Numbers. */
      uint32_t source = number_source(l, arg);
      uint32_t words[2] = {source == V3_F32 ? 7 : 4, l->value[arg]};
      args[k + 1] = instruction(l, V3_CONVERT, V3_F64, 2, words);
    } else {
      uint32_t boxed = read_value(l, arg);
      args[k + 1] = instruction(l, V3_UNBOX, type, 1, &boxed);
    }
  }
  uint32_t result = typed_result(target);
  uint32_t value = instruction(l, V3_CALL, result, target->arity + 1, args);
  return result ? value : l->nil;
}

static uint32_t numeric_binary(Lower *l, uint32_t op, uint32_t x, uint32_t y) {
  const uint32_t ops[] = {V3_ADD, V3_SUB, V3_MUL, V3_DIV, V3_FREM};
  return instruction(l, ops[op], V3_F64, 2, (uint32_t[]){x - 1, y - 1});
}

#include "inline_number.h"

static void lower_function(Lower *l, const uint32_t *literals) {
  uint32_t inline_budget = INLINE_BUDGET;
  const ZxFunction *source = l->fn;
  Promoted promoted = {0};
  l->fn = promote_locals(source, l->pack, &promoted);
  const ZxFunction *f = l->fn;
  if (f->locals < f->arity) {
    zx_error("ZX01 invalid local count");
  }
  if (!f->length) {
    zx_error("ZX01 requires function bodies");
  }
  /* Every table below has function lifetime. Reserve their combined size
     once and reset only the part in use. Liveness matrices depend on the
     reachable block count and are sized separately during analysis. */
  uint64_t words =
      (uint64_t)f->length + 7ULL * f->registers + 3ULL * f->locals + f->captures;
  if (words > UINT32_MAX / 4) {
    zx_error("ZX01 function too large");
  }
  Graph *scratch = &l->link->scratch;
  scratch->size = 0;
  l->blocks = reserve(scratch, words);
  memset(l->blocks, 0, words * sizeof *l->blocks);
  l->value = l->blocks + f->length;
  l->spill = l->value + f->registers;
  l->dirty = l->spill + f->registers;
  l->named = l->dirty + f->registers;
  l->numbers = l->named + f->registers;
  l->uses = l->numbers + f->registers;
  l->flow = l->uses + f->registers;
  l->locals = l->flow + f->registers;
  l->cell = l->locals + f->locals;
  l->local_numbers = l->cell + f->locals;
  l->captures = l->local_numbers + f->locals;
  for (uint32_t i = 0; i < f->registers; i++) {
    l->spill[i] = NONE;
  }
  l->typed = calloc(f->registers ? f->registers : 1, 1);
  if (!l->typed) {
    zx_error("out of memory");
  }
  l->entry_types = NULL;
  uint32_t *end = analyze(l);
  /* Typed values cross edges as raw words or box before a dynamic input,
     with or without agreed entry types. */
  if (!l->edge_words) {
    l->edge_words = slots(f->registers);
  }
  const uint32_t *first = l->live, *second = l->live;
  l->next = l->pack && !l->init ? 1 : f->arity;
  if (!l->pack) {
    for (uint32_t i = 0; i < f->arity; i++) {
      record_type(l, i, parameter(f, i));
    }
  }
  start_block(l, l->next);
  if (f->code[0].op == ZX_OP_LUA_DEBUG_INFO) {
    instruction(l, V3_DEBUG_INFO, V3_VOID, f->code[0].count, f->code[0].args);
  }
  l->nil = instruction(l, V3_UNDEFINED, V3_DYN, 0, NULL);
  for (uint32_t i = 0; i < f->locals; i++) {
    uint32_t arg = i < f->arity ? i : l->nil;
    int typed = !l->pack && i < f->arity && typed_parameter(f, i);
    if (typed && l->cell[i]) {
      zx_error("ZX01 typed parameter %u cannot be a shared cell", i);
    }
    if (!typed && i < f->arity && parameter(f, i) != V3_DYN) {
      arg = EMIT(BOX, DYN, i);
    }
    l->locals[i] = l->cell[i] ? EMIT(NEW, CELL, arg) : arg;
    if (i < f->arity && parameter(f, i) == V3_F64) {
      l->local_numbers[i] = i + 1;
    }
  }
  for (uint32_t i = 0; i < f->captures; i++) {
    l->captures[i] = l->init ? instruction(l, V3_ENV_CELL, V3_CELL, 0, NULL)
                             : EMIT(CAPTURE, CELL, i);
  }
  for (uint32_t i = 0; i < f->registers; i++) {
    if (l->spill[i] != NONE) {
      l->spill[i] = EMIT(NEW, CELL, l->nil);
    }
  }
  transfer(l, V3_JUMP, 0, 1, 0, 1);
  for (uint32_t i = 0; i < f->length; i++) {
    if (!l->blocks[i]) {
      continue;
    }
    if (l->blocks[i] != NONE) {
      if (i && l->blocks[i - 1] && !ends_block(f->code[i - 1].op)) {
        flush_values(l, l->blocks[i], 0);
        if (f->code[i - 1].op == ZX_OP_CLEAR) {
          transfer(l, V3_SCOPE_EXIT, 0, l->blocks[i], 0, 0);
        } else {
          transfer(l, V3_JUMP, 0, l->blocks[i], 0, 0);
        }
      }
      flow_block(l, l->blocks[i]);
      live_successors(l, end[l->blocks[i]], &first, &second);
    }
    const ZxInstruction *op = &f->code[i];
    const uint32_t *a = op->args;
    uint32_t v = 0, raw = 0, code = op->op, number = 0;
    /* Literal fields have already been evaluated. A recycled register may
     * escape in another block. Check this definition and both outgoing edges
     * before dropping the allocation, and keep debugger-visible bindings. */
    if (code == ZX_OP_OBJECT && !l->reads[i] && !l->named[a[0]] &&
        !word_bit(first, a[0]) && !word_bit(second, a[0])) {
      continue;
    }
    if ((code == ZX_OP_BINARY && a[1] <= 1 && normalized_sum(l, i)) ||
        (code == ZX_OP_CALL && op->count == 4 && !l->named[a[1]] &&
         (word_fact(&l->ranges, l->value[a[1]]).flags & WORD_IMUL))) {
      WordFact x = word_fact(&l->ranges,
                             l->numbers[a[2]] ? l->numbers[a[2]] - 1 : l->value[a[2]]);
      WordFact y = word_fact(&l->ranges,
                             l->numbers[a[3]] ? l->numbers[a[3]] - 1 : l->value[a[3]]);
      int mul = code == ZX_OP_CALL;
      if (has_bits(x) && has_bits(y) &&
          (mul || ((x.flags & (WORD_UNSIGNED | WORD_SIGNED)) &&
                   (y.flags & (WORD_UNSIGNED | WORD_SIGNED))))) {
        uint32_t left = word_bits(l, x), right = word_bits(l, y);
        uint32_t kind = mul ? V3_MUL : a[1] ? V3_SUB : V3_ADD;
        raw = instruction(l, kind, V3_I32, 2, (uint32_t[]){left, right});
        v = box_word(l, raw,
                     (WordFact){0, WORD_NUMBER | (mul ? WORD_SIGNED : WORD_UNSIGNED),
                                UINT32_MAX, 0});
        l->numbers[a[0]] = 0;
        write_value(l, a[0], v);
        continue;
      }
    }
    /* Raw IDs come from checked parameters or a local or dominating
       definition. Never infer types from source names. */
    if (((code == ZX_OP_BINARY && a[1] <= 4) ||
         (code == ZX_OP_LUA_ARITH && a[1] <= ZX_LUA_DIV)) &&
        l->numbers[a[2]] && l->numbers[a[3]]) {
      /* Lua modulo rounds down. Only the truncating remainder maps to frem. */
      raw = numeric_binary(l, a[1], l->numbers[a[2]], l->numbers[a[3]]);
      l->numbers[a[0]] = raw + 1;
      write_value(l, a[0], NONE);
      continue;
    }
    if (((code == ZX_OP_UNARY && a[1] == 1) ||
         (code == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_UNM)) &&
        l->numbers[a[2]]) {
      raw = EMIT(NEG, F64, l->numbers[a[2]] - 1);
      l->numbers[a[0]] = raw + 1;
      write_value(l, a[0], NONE);
      continue;
    }
    if (((code == ZX_OP_BINARY && a[1] >= 6 && a[1] <= 11) ||
         (code == ZX_OP_LUA_COMPARE && a[1] <= ZX_LUA_GE)) &&
        l->numbers[a[2]] && l->numbers[a[3]]) {
      const uint32_t predicates[] = {0, 1, 10, 11, 12, 13};
      uint32_t predicate = predicates[code == ZX_OP_BINARY ? a[1] - 6 : a[1]];
      raw = EMIT(COMPARE, BOOL, predicate, l->numbers[a[2]] - 1, l->numbers[a[3]] - 1);
      uint32_t reg = a[0];
      l->numbers[reg] = 0;
      /* A sole adjacent branch can consume the bool directly. The frontend
         branches on false, whereas the wire format lists the true edge first. */
      if (i + 1 < f->length && l->blocks[i + 1] == NONE && op[1].op == ZX_OP_BRANCH &&
          op[1].args[0] == reg && l->uses[reg] == 1 && !l->flow[reg] &&
          l->spill[reg] == NONE) {
        uint32_t yes = l->blocks[i + 2], no = l->blocks[op[1].args[1]];
        flush_values(l, yes, no);
        transfer(l, V3_BRANCH, raw, yes, no, 0);
        ++i;
      } else if (l->named[reg]) {
        write_value(l, reg, EMIT(BOX, DYN, raw));
      } else {
        write_typed(l, reg, raw, V3_BOOL);
      }
      continue;
    }
    /* Logical negation and truth tests of a proved bool stay typed. */
    if (((code == ZX_OP_UNARY && a[1] == 0) ||
         (code == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_NOT) || code == ZX_OP_LUA_TEST) &&
        !l->named[a[0]] && l->typed[a[code == ZX_OP_LUA_TEST ? 1 : 2]] == V3_BOOL) {
      uint32_t x = l->value[a[code == ZX_OP_LUA_TEST ? 1 : 2]];
      write_typed(l, a[0], code == ZX_OP_LUA_TEST ? x : EMIT(NOT, BOOL, x), V3_BOOL);
      continue;
    }
    if (code == ZX_OP_UNARY && a[1] == 2 && l->numbers[a[2]]) {
      l->numbers[a[0]] = l->numbers[a[2]];
      write_value(l, a[0], NONE);
      continue;
    }
    switch (code) {
    case ZX_OP_CLEAR:
      for (uint32_t j = 0; j < a[1]; j++) {
        uint32_t reg = a[0] + j;
        if (l->spill[reg] != NONE) {
          EMIT(SET, VOID, l->spill[reg], l->nil);
        }
        l->value[reg] = l->nil;
        l->numbers[reg] = l->dirty[reg] = l->typed[reg] = 0;
      }
      continue;
    case ZX_OP_LINE:
      EMIT(LINE, VOID, a[0]);
      continue;
    case ZX_OP_LUA_DEBUG_INFO:
      continue;
    case ZX_OP_LUA_DEBUG_SCOPE: {
      uint32_t *scope = operands(l, op->count);
      memcpy(scope, a, op->count * sizeof *scope);
      for (uint32_t k = 3; k < op->count; k += 2) {
        uint32_t slot = a[k] >> 1;
        scope[k] = (a[k] & 1) ? l->locals[slot] : l->spill[slot];
      }
      instruction(l, V3_DEBUG_SCOPE, V3_VOID, op->count, scope);
      continue;
    }
    case ZX_OP_UNDEFINED:
      v = l->nil;
      break;
    case ZX_OP_NULL:
      v = instruction(l, V3_NULL, V3_DYN, 0, NULL);
      break;
    case ZX_OP_I32: {
      /* A binary dependency is decoded to register operations before linking.
       * Restore its typed operands rather than encoding an opaque intrinsic. */
      if (a[1] == V3_CONVERT && a[2] >= 5) {
        if (!l->numbers[a[3]]) {
          zx_error("ZX01 missing conversion input");
        }
        raw = EMIT(CONVERT, I32, a[2], l->numbers[a[3]] - 1);
      } else {
        uint32_t x = word_operand(l, a[3]);
        if (a[1] == V3_CONVERT) {
          raw = EMIT(CONVERT, F64, a[2], x);
          number = raw + 1;
          v = NONE;
          break;
        }
        uint32_t y = word_operand(l, a[4]);
        raw = a[1] == V3_COMPARE ? EMIT(COMPARE, BOOL, a[2], x, y)
                                 : instruction(l, a[1], V3_I32, a[1] == V3_NEG ? 1 : 2,
                                               (uint32_t[]){x, y});
      }
      v = EMIT(BOX, DYN, raw);
      break;
    }
    case ZX_OP_NUMBER:
      raw = EMIT(CONST, F64, a[1], a[2]);
      number = raw + 1;
      v = NONE;
      break;
    case ZX_OP_BOOLEAN:
      raw = EMIT(CONST, BOOL, a[1]);
      if (!l->named[a[0]]) {
        write_typed(l, a[0], raw, V3_BOOL);
        continue;
      }
      v = EMIT(BOX, DYN, raw);
      break;
    case ZX_OP_STRING:
      raw = EMIT(STRING, TEXT, a[1]);
      v = EMIT(BOX, DYN, raw);
      break;
    case ZX_OP_LUA_STRING:
      raw = EMIT(LITERAL, BYTES, literals[a[1]]);
      v = EMIT(BOX, DYN, raw);
      break;
    case ZX_OP_NATIVE:
    case ZX_OP_SERVICE:
    case ZX_OP_VALUE_SERVICE:
      raw = EMIT(HOST_BIND, FN, l->imports[zx03_interface(code)][a[1]] - 1);
      v = EMIT(BOX, DYN, raw);
      break;
    case ZX_OP_RESOURCE:
      raw = EMIT(RESOURCE, BYTES, a[1]);
      v = EMIT(BOX, DYN, raw);
      break;
    case ZX_OP_LUA_TAILCALL: {
      uint32_t *args = operands(l, op->count - 1);
      args[0] = a[1];
      for (uint32_t k = 2; k < op->count; k++) {
        args[k - 1] = read_value(l, a[k]);
      }
      instruction(l, V3_TAIL_DYN, V3_VOID, op->count - 1, args);
      continue;
    }
    case ZX_OP_MOVE:
      if (l->typed[a[1]] && !l->named[a[0]]) {
        write_typed(l, a[0], l->value[a[1]], l->typed[a[1]]);
        continue;
      }
      v = read_value(l, a[1]);
      number = l->numbers[a[1]];
      break;
    case ZX_OP_GLOBAL_GET: {
      uint32_t type = slot_type(l, a[1], a[2]);
      if (type != V3_DYN) {
        if (a[1] != f->module) {
          zx_error("ZX01 typed global %u.%u read from module %u", a[1], a[2],
                   f->module);
        }
        uint32_t words[2] = {a[1], a[2]};
        write_typed(l, a[0], instruction(l, V3_GLOBAL_GET, type, 2, words), type);
        continue;
      }
      number = inline_number(l, &i, &inline_budget);
      if (number) {
        a = f->code[i].args;
        v = NONE;
        break;
      }
      uint32_t id = accessor(l->link, f->module, a[1], a[2], 0);
      v = id == NONE ? EMIT(GLOBAL_GET, DYN, a[1], a[2]) : EMIT(CALL, DYN, id);
      break;
    }
    case ZX_OP_GLOBAL_SET: {
      uint32_t type = slot_type(l, a[0], a[1]);
      if (type != V3_DYN) {
        if (a[0] != f->module) {
          zx_error("ZX01 typed global %u.%u written from module %u", a[0], a[1],
                   f->module);
        }
        uint32_t words[3] = {a[0], a[1], read_typed(l, a[2], type)};
        instruction(l, V3_GLOBAL_SET, V3_VOID, 3, words);
        continue;
      }
      uint32_t id = accessor(l->link, f->module, a[0], a[1], 1);
      v = read_value(l, a[2]);
      if (id == NONE) {
        EMIT(GLOBAL_SET, VOID, a[0], a[1], v);
      } else {
        EMIT(CALL, VOID, id, v);
      }
      continue;
    }
    case ZX_OP_I32_ARGUMENT:
    case ZX_OP_TYPED_ARGUMENT:
      /* A decoded image reads its typed parameters with these. */
      if (l->pack || a[1] >= f->arity || !typed_parameter(f, a[1])) {
        zx_error("ZX01 untyped parameter %u read as a typed argument", a[1]);
      }
      write_typed(l, a[0], l->locals[a[1]], typed_parameter(f, a[1]));
      continue;
    case ZX_OP_LOCAL_GET:
      if (!l->pack && a[1] < f->arity && typed_parameter(f, a[1])) {
        write_typed(l, a[0], l->locals[a[1]], parameter(f, a[1]));
        continue;
      }
      if (!l->cell[a[1]]) {
        v = l->locals[a[1]];
        number = l->local_numbers[a[1]];
      } else {
        v = EMIT(GET, DYN, l->locals[a[1]]);
      }
      break;
    case ZX_OP_CAPTURE_GET:
      v = EMIT(GET, DYN, l->captures[a[1]]);
      break;
    case ZX_OP_CELL_LOCAL:
    case ZX_OP_CELL_CAPTURE:
      /* The frontends assemble captures immediately before CLOSURE. A
         temporary can share a register number with a named Lua local in
         another scope. Keep its cell identity in SSA, outside the local's
         dynamic spill slot, until the closure consumes it. */
      l->value[a[0]] = code == ZX_OP_CELL_LOCAL ? l->locals[a[1]] : l->captures[a[1]];
      l->dirty[a[0]] = l->numbers[a[0]] = 0;
      continue;
    case ZX_OP_LOCAL_NEW:
    case ZX_OP_LOCAL_SET:
      v = read_value(l, a[1]);
      if (!l->cell[a[0]]) {
        l->locals[a[0]] = v;
        l->local_numbers[a[0]] = l->numbers[a[1]];
      } else if (code == ZX_OP_LOCAL_NEW) {
        EMIT(RENEW, VOID, l->locals[a[0]], v);
      } else {
        EMIT(SET, VOID, l->locals[a[0]], v);
      }
      continue;
    case ZX_OP_CAPTURE_SET:
      v = read_value(l, a[1]);
      EMIT(SET, VOID, l->captures[a[0]], v);
      continue;
    case ZX_OP_DIRECT: {
      v = direct_call(l, a[1], op);
      if (v == NONE) {
        const ZxFunction *target = &l->link->program->functions[a[1]];
        uint32_t k = 0;
        while (k < target->arity && k + 2 < op->count &&
               (!typed_parameter(target, k) ||
                l->typed[a[k + 2]] == parameter(target, k))) {
          k++;
        }
        char name[64] = {0};
        ZxValue text = l->link->program->strings[target->name];
        for (size_t c = 0; text.type == ZX_STRING && c < text.heap->length && c < 63;
             c++) {
          name[c] = (char)text.heap->text[c];
        }
        zx_error(
            "ZX01 invalid linked direct call to function %u %s (arity %u, %u operands, "
            "module %u, init %u, parameter %u tag %u holds %u, tags %u %u, packs %u, "
            "from module %u)",
            a[1], name, target->arity, op->count - 2, target->module,
            l->link->program->modules[target->module].init == a[1], k,
            k < target->arity ? target->parameters[k] : 0,
            k + 2 < op->count ? l->typed[a[k + 2]] : 0,
            target->arity > 0 ? target->parameters[0] : 0,
            target->arity > 1 ? target->parameters[1] : 0, l->packs[a[1]], f->module);
      }
      uint32_t type = typed_result(&l->link->program->functions[a[1]]);
      if (zx03_scalar(type)) {
        write_typed(l, a[0], v, type);
        continue;
      }
      break;
    }
    case ZX_OP_CLOSURE: {
      uint32_t reg = a[0];
      const ZxInstruction *call = op + 1;
      v = NONE;
      if (op->count == 2 && i + 1 < f->length && l->blocks[i + 1] == NONE &&
          !l->named[reg] && l->uses[reg] == 1 && call->op == ZX_OP_CALL &&
          call->args[1] == reg) {
        v = direct_call(l, a[1], call);
      }
      if (v != NONE) {
        l->numbers[a[0]] = 0;
        a = f->code[++i].args;
        uint32_t type = typed_result(&l->link->program->functions[op->args[1]]);
        if (zx03_scalar(type)) {
          write_typed(l, a[0], v, type);
          continue;
        }
        break;
      }
      uint32_t *args = operands(l, op->count - 1);
      args[0] = a[1];
      for (uint32_t k = 2; k < op->count; k++) {
        if (l->value[a[k]] == NONE) {
          zx_error("ZX01 missing closure cell");
        }
        args[k - 1] = l->value[a[k]];
      }
      raw = instruction(l, V3_CLOSURE, V3_FN, op->count - 1, args);
      v = EMIT(BOX, DYN, raw);
      break;
    }
    case ZX_OP_ARGUMENT:
    case ZX_OP_VARARGS:
      /* The reader projects fixed parameters into registers as ARGUMENT too.
         When linking a decoded image, reuse the immutable entry value, even
         if the corresponding mutable local has since been assigned. */
      if (!l->pack && code == ZX_OP_ARGUMENT && a[1] < f->arity) {
        uint32_t type = parameter(f, a[1]);
        uint32_t typed = typed_parameter(f, a[1]);
        if (typed) {
          /* A decoded image materializes a typed parameter as ARGUMENT too.
             Keep the raw exact-typed value so later typed reads and the
             MOVEs that carry it preserve the type. */
          write_typed(l, a[0], a[1], typed);
          continue;
        }
        if (l->precise && !l->named[a[0]] && type == V3_BOOL) {
          write_typed(l, a[0], a[1], V3_BOOL);
          continue;
        }
        v = type == V3_DYN ? a[1] : EMIT(BOX, DYN, a[1]);
        if (type == V3_F64) {
          number = a[1] + 1;
        }
        break;
      }
      if (l->pack && l->init) {
        /* A module initializer always receives zero arguments. */
        v = code == ZX_OP_ARGUMENT ? l->nil : EMIT(INTRINSIC, DYN, ZX_OP_LUA_VALUES, 0);
        break;
      }
      if (!l->pack) {
        zx_error(
            "ZX01 unexpected argument pack in module %u (result %u, arity %u, op %u)",
            f->module, f->result, f->arity, code);
      }
      v = code == ZX_OP_ARGUMENT ? EMIT(ARGUMENT, DYN, 0, a[1])
                                 : EMIT(REST, DYN, 0, a[1]);
      break;
    case ZX_OP_TYPED: {
      int unary = a[2] == V3_NEG;
      uint32_t x = read_typed(l, a[3], a[1]);
      uint32_t y = unary ? x : read_typed(l, a[4], a[1]);
      uint32_t words[2] = {x, y};
      write_typed(l, a[0], instruction(l, a[2], a[1], unary ? 1 : 2, words), a[1]);
      continue;
    }
    case ZX_OP_TYPED_COMPARE: {
      uint32_t x = read_typed(l, a[3], a[1]), y = read_typed(l, a[4], a[1]);
      write_typed(l, a[0], EMIT(COMPARE, BOOL, a[2], x, y), V3_BOOL);
      continue;
    }
    case ZX_OP_TYPED_CONVERT: {
      uint32_t words[2] = {a[1], read_typed(l, a[4], a[2])};
      uint32_t id = a[1] == 9 ? instruction(l, V3_BITS, a[3], 1, words + 1)
                              : instruction(l, V3_CONVERT, a[3], 2, words);
      write_typed(l, a[0], id, a[3]);
      continue;
    }
    case ZX_OP_TYPED_CONST: {
      uint32_t n = a[1] == V3_I64 || a[1] == V3_F64 ? 2 : 1;
      write_typed(l, a[0], instruction(l, V3_CONST, a[1], n, a + 2), a[1]);
      continue;
    }
    case ZX_OP_TYPED_SELECT: {
      uint32_t type = l->typed[a[2]];
      if (!type) {
        zx_error("ZX01 select of an untyped register");
      }
      uint32_t words[3] = {read_typed(l, a[1], V3_BOOL), read_typed(l, a[2], type),
                           read_typed(l, a[3], type)};
      write_typed(l, a[0], instruction(l, V3_SELECT, type, 3, words), type);
      continue;
    }
    case ZX_OP_TYPED_UNBOX: {
      uint32_t x = read_value(l, a[2]);
      write_typed(l, a[0], instruction(l, V3_UNBOX, a[1], 1, &x), a[1]);
      continue;
    }
    case ZX_OP_TYPED_LOAD: {
      uint32_t type = zx03_load_type(a[1]);
      uint32_t words[2] = {a[1], read_typed(l, a[2], V3_I32)};
      uint32_t id = instruction(l, V3_LOAD, type, 2, words);
      if (type == V3_DYN) {
        v = id;
        break;
      }
      write_typed(l, a[0], id, type);
      continue;
    }
    case ZX_OP_TYPED_STORE: {
      uint32_t type = zx03_store_type(a[0]);
      uint32_t words[3] = {a[0], read_typed(l, a[1], V3_I32), 0};
      words[2] = type == V3_DYN ? read_value(l, a[2]) : read_typed(l, a[2], type);
      instruction(l, V3_STORE, V3_VOID, 3, words);
      continue;
    }
    case ZX_OP_TYPED_MEMORY: {
      uint32_t types[3], result, words[4] = {a[1]};
      uint32_t count = zx03_memory_shape(a[1], types, &result);
      for (uint32_t k = 0; k < count; k++) {
        words[k + 1] = types[k] == V3_DYN ? read_value(l, a[k + 2])
                                          : read_typed(l, a[k + 2], types[k]);
      }
      uint32_t id = instruction(l, V3_MEMORY, result, count + 1, words);
      if (result == V3_DYN) {
        v = id;
        break;
      }
      if (result) {
        write_typed(l, a[0], id, result);
      } else {
        write_value(l, a[0], l->nil);
      }
      continue;
    }
    case ZX_OP_JUMP:
      flush_values(l, l->blocks[a[0]], 0);
      transfer(l, V3_JUMP, 0, l->blocks[a[0]], 0, 0);
      continue;
    case ZX_OP_BRANCH:
      /* The frontend branches on false; the wire lists the true edge first. */
      if (l->typed[a[0]] == V3_BOOL) {
        v = l->value[a[0]];
        flush_values(l, l->blocks[a[1]], l->blocks[i + 1]);
        transfer(l, V3_BRANCH, v, l->blocks[i + 1], l->blocks[a[1]], 0);
        continue;
      }
      v = read_value(l, a[0]);
      flush_values(l, l->blocks[a[1]], l->blocks[i + 1]);
      raw = EMIT(INTRINSIC, DYN, ZX_OP_UNARY, 0, v);
      v = EMIT(UNBOX, BOOL, raw);
      transfer(l, V3_BRANCH, v, l->blocks[a[1]], l->blocks[i + 1], 0);
      continue;
    case ZX_OP_THROW:
      v = read_value(l, a[0]);
      EMIT(THROW, VOID, v);
      continue;
    case ZX_OP_RETURN:
      if (l->init || typed_result(f) == V3_VOID) {
        instruction(l, V3_RETURN, V3_VOID, 0, NULL);
      } else if (typed_result(f) != V3_DYN) {
        v = read_typed(l, a[0], typed_result(f));
        EMIT(RETURN, VOID, v);
      } else {
        v = read_value(l, a[0]);
        EMIT(RETURN, VOID, v);
      }
      continue;
    default: {
      const char *roles = zx03_roles(code);
      if (!roles) {
        zx_error("ZX01 unsupported operation %u in module %u at instruction %u", code,
                 f->module, i);
      }
      int setter = zx03_setter(code);
      size_t n = (size_t)op->count + setter;
      uint32_t *args = operands(l, n);
      args[0] = code;
      for (uint32_t k = 1; k < n; k++) {
        uint32_t x = a[k - setter];
        args[k] = zx03_role(code, roles, k - 1) == 'v' ? read_value(l, x) : x;
      }
      v = instruction(l, V3_INTRINSIC, setter ? V3_VOID : V3_DYN, n, args);
      if (setter) {
        continue;
      }
      /* Language semantics alone prove some results even with dynamic
       * operands: JavaScript comparisons always return bool, not and Lua
       * truth tests are plain truth checks, and unary plus coerces to
       * number. A bitwise operation or tilde with one Number operand cannot
       * return BigInt, because mixing throws, so its returning result is a
       * Number too. Concatenation, the other arithmetic and unary minus can
       * produce strings, BigInt or metamethod results, so only the fast
       * paths above type those. The intrinsic still ran, so the unbox
       * keeps behavior bit-identical while the next operation stays typed
       * instead of re-boxing through the dynamic value. */
      uint32_t proof = 0;
      switch (code) {
      case ZX_OP_LUA_TEST:
        proof = V3_BOOL;
        break;
      case ZX_OP_LUA_UNARY:
        /* typed_flow proves Lua not bool whatever its operand; the block
           entries it plans expect this exact typed value. */
        proof = a[1] == ZX_LUA_NOT ? V3_BOOL : 0;
        break;
      case ZX_OP_UNARY:
        proof = a[1] == 0                            ? V3_BOOL
                : a[1] == 2                          ? V3_F64
                : a[1] == 3 && number_operand(l, a[2]) ? V3_F64
                                                       : 0;
        break;
      case ZX_OP_BINARY:
        proof = a[1] >= 6 && a[1] <= 11 ? V3_BOOL
                : a[1] >= 12 && a[1] <= 17 &&
                          (number_operand(l, a[2]) || number_operand(l, a[3]))
                    ? V3_F64
                    : 0;
        break;
      default:
        break;
      }
      if (proof == V3_BOOL) {
        uint32_t bool_id = EMIT(UNBOX, BOOL, v);
        if (l->named[a[0]]) {
          write_value(l, a[0], EMIT(BOX, DYN, bool_id));
        } else {
          write_typed(l, a[0], bool_id, V3_BOOL);
        }
        continue;
      }
      if (proof == V3_F64) {
        number = EMIT(UNBOX, F64, v) + 1;
      }
    }
    }
    l->numbers[a[0]] = number;
    write_value(l, a[0], v);
  }
  free(end);
  free(promoted.code);
  free(promoted.words);
  l->fn = source;
  free(l->typed);
  free(l->entry_types);
  l->typed = l->entry_types = NULL;
  free(l->types.words);
  free(l->expressions);
  free(l->reads);
  free(l->unsigned_inputs);
  free(l->word_inputs);
  free(l->edge_words);
  free(l->ranges.values);
  free(l->live);
}

#undef EMIT

static int initializer(const ZxProgram *p, uint32_t i) {
  return p->modules[p->functions[i].module].init == i;
}

static uint32_t intern_ascii(Graph *g, const ZxProgram *p, const char *name,
                             size_t table) {
  size_t n = strlen(name);
  for (uint32_t i = 0; i < p->string_count; i++) {
    ZxHeap *s = p->strings[i].heap;
    if (s->length != n) {
      continue;
    }
    size_t j = 0;
    while (j < n && s->text[j] == (unsigned char)name[j]) {
      j++;
    }
    if (j == n) {
      return i;
    }
  }
  uint32_t id = g->words[table]++;
  push(g, n);
  for (size_t i = 0; i < n; i += 2) {
    push(g, (unsigned char)name[i] | (uint32_t)(unsigned char)name[i + 1] << 16);
  }
  return id;
}

/* The compacted program owns rewritten argument vectors the original shares,
   so they are tracked for release. */
typedef struct PrunedProgram {
  ZxProgram program;
  uint32_t ***args;
  uint32_t *counts;
} PrunedProgram;

/* Drop functions and whole modules the root initializer and reachable
   cross-module references cannot reach. The entry and view name root-module
   slots holding closures, not functions: the runtime calls whatever those
   slots hold, so they need no function root. Statically stored closures come
   from the root initializer, whose CLOSURE targets stay; a C99 entry closure
   is created by the host at run time. ZX_OP_DIRECT a[1] is a call edge;
   ZX_OP_CLOSURE immediates escape into values the program may store anywhere,
   so those targets stay; GLOBAL_GET a[1] and GLOBAL_SET a[0] name the module
   whose slots they touch. The package linker remaps function ids in exactly
   the same operands, so compacting them with the same rule is sound. Returns
   NULL when nothing is droppable; the caller frees the result with
   free_pruned_program. */
static PrunedProgram *prune_program(const ZxProgram *p) {
  uint32_t n = p->function_count;
  if (!n) {
    return NULL;
  }
  unsigned char *keep = calloc(n, 1);
  uint32_t *pending = malloc(n * sizeof *pending);
  if (!keep || !pending) {
    zx_error("out of memory");
  }
  size_t top = 0;
  unsigned char *live_m = calloc(p->module_count ? p->module_count : 1, 1);
  if (!live_m) {
    zx_error("out of memory");
  }
  /* The root initializer runs without a caller. A library module is live
     when reachable code reads or writes its slots, and a live module's
     initializer runs at startup, so it is a root too. */
  if (p->root < p->module_count && !live_m[p->root]) {
    live_m[p->root] = 1;
    if (p->modules[p->root].init < n && !keep[p->modules[p->root].init]) {
      keep[p->modules[p->root].init] = 1;
      pending[top++] = p->modules[p->root].init;
    }
  }
  /* Every initializer runs at startup whether or not anything reads the
     module's slots: imports run for side effects alone (a CSS barrel only
     registers its stylesheets), so dropping the module would drop the
     registration. Roots below therefore include all initializers. */
  for (uint32_t m = 0; m < p->module_count; m++) {
    if (!live_m[m]) {
      live_m[m] = 1;
      uint32_t init = p->modules[m].init;
      if (init < n && !keep[init]) {
        keep[init] = 1;
        pending[top++] = init;
      }
    }
  }
  while (top) {
    const ZxFunction *f = &p->functions[pending[--top]];
    if (!live_m[f->module]) {
      live_m[f->module] = 1;
      uint32_t init = p->modules[f->module].init;
      if (init < n && !keep[init]) {
        keep[init] = 1;
        pending[top++] = init;
      }
    }
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      if (op->op == ZX_OP_GLOBAL_SET && op->count >= 1 &&
          op->args[0] < p->module_count && !live_m[op->args[0]]) {
        live_m[op->args[0]] = 1;
        uint32_t init = p->modules[op->args[0]].init;
        if (init < n && !keep[init]) {
          keep[init] = 1;
          pending[top++] = init;
        }
      }
      if (op->op == ZX_OP_GLOBAL_GET && op->count >= 2 &&
          op->args[1] < p->module_count && !live_m[op->args[1]]) {
        live_m[op->args[1]] = 1;
        uint32_t init = p->modules[op->args[1]].init;
        if (init < n && !keep[init]) {
          keep[init] = 1;
          pending[top++] = init;
        }
      }
      if (op->count < 2) {
        continue;
      }
      if (op->op == ZX_OP_DIRECT || op->op == ZX_OP_CLOSURE) {
        uint32_t target = op->args[1];
        if (target < n && !keep[target]) {
          keep[target] = 1;
          pending[top++] = target;
        }
      }
    }
  }
  uint32_t kept = 0, kept_m = 0;
  for (uint32_t i = 0; i < n; i++) {
    kept += keep[i] != 0;
  }
  for (uint32_t m = 0; m < p->module_count; m++) {
    kept_m += live_m[m] != 0;
  }
  if (kept == n && kept_m == p->module_count) {
    free(keep);
    free(pending);
    free(live_m);
    return NULL;
  }
  uint32_t *remap = malloc(n * sizeof *remap);
  uint32_t *m_remap = malloc((p->module_count ? p->module_count : 1) * sizeof *m_remap);
  PrunedProgram *owned = malloc(sizeof *owned);
  ZxFunction *functions = malloc(kept * sizeof *functions);
  ZxModule *modules = malloc((kept_m ? kept_m : 1) * sizeof *modules);
  if (!remap || !m_remap || !owned || !functions || !modules) {
    zx_error("out of memory");
  }
  uint32_t out = 0;
  for (uint32_t i = 0; i < n; i++) {
    remap[i] = keep[i] ? out++ : 0xffffffffu;
  }
  uint32_t om = 0;
  for (uint32_t m = 0; m < p->module_count; m++) {
    m_remap[m] = live_m[m] ? om++ : 0xffffffffu;
  }
  owned->args = malloc(kept * sizeof *owned->args);
  owned->counts = malloc(kept * sizeof *owned->counts);
  if (!owned->args || !owned->counts) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < n; i++) {
    if (!keep[i]) {
      continue;
    }
    ZxFunction f = p->functions[i];
    f.module = m_remap[f.module];
    f.code = malloc((f.length ? f.length : 1) * sizeof *f.code);
    if (!f.code) {
      zx_error("out of memory");
    }
    memcpy(f.code, p->functions[i].code, f.length * sizeof *f.code);
    uint32_t rewrites = 0;
    for (uint32_t j = 0; j < f.length; j++) {
      ZxInstruction *op = &f.code[j];
      if ((op->count >= 2 &&
               (op->op == ZX_OP_DIRECT || op->op == ZX_OP_CLOSURE)) ||
          (op->op == ZX_OP_GLOBAL_SET && op->count >= 1) ||
          (op->op == ZX_OP_GLOBAL_GET && op->count >= 2)) {
        rewrites++;
      }
    }
    owned->args[remap[i]] = rewrites ? malloc(rewrites * sizeof **owned->args) : NULL;
    owned->counts[remap[i]] = 0;
    uint32_t w = 0;
    for (uint32_t j = 0; j < f.length; j++) {
      ZxInstruction *op = &f.code[j];
      int rewrite = (op->count >= 2 &&
                         (op->op == ZX_OP_DIRECT || op->op == ZX_OP_CLOSURE)) ||
                    (op->op == ZX_OP_GLOBAL_SET && op->count >= 1) ||
                    (op->op == ZX_OP_GLOBAL_GET && op->count >= 2);
      if (rewrite) {
        uint32_t *args = malloc(op->count * sizeof *args);
        if (!args || !owned->args[remap[i]]) {
          zx_error("out of memory");
        }
        memcpy(args, op->args, op->count * sizeof *args);
        if (op->op == ZX_OP_DIRECT || op->op == ZX_OP_CLOSURE) {
          args[1] = remap[args[1]];
        } else if (op->op == ZX_OP_GLOBAL_SET) {
          args[0] = m_remap[args[0]];
        } else {
          args[1] = m_remap[args[1]];
        }
        op->args = args;
        owned->args[remap[i]][w++] = args;
        owned->counts[remap[i]] = w;
      }
    }
    functions[remap[i]] = f;
  }
  for (uint32_t m = 0; m < p->module_count; m++) {
    if (!live_m[m]) {
      continue;
    }
    modules[m_remap[m]] = p->modules[m];
    modules[m_remap[m]].init = remap[p->modules[m].init];
  }
  free(keep);
  free(pending);
  free(live_m);
  owned->program = *p;
  owned->program.function_count = kept;
  owned->program.functions = functions;
  owned->program.module_count = kept_m;
  owned->program.modules = modules;
  owned->program.root = m_remap[owned->program.root];
  /* Entry and view stay root-module slot indices; compaction only moves
     functions and whole modules, never a live module's slots. */
  free(remap);
  free(m_remap);
  return owned;
}
static void free_pruned_program(PrunedProgram *owned) {
  if (!owned) {
    return;
  }
  for (uint32_t i = 0; i < owned->program.function_count; i++) {
    for (uint32_t j = 0; j < owned->counts[i]; j++) {
      free(owned->args[i][j]);
    }
    free(owned->args[i]);
    free(owned->program.functions[i].code);
  }
  free(owned->args);
  free(owned->counts);
  free(owned->program.functions);
  free(owned->program.modules);
  free(owned);
}

CompilerImage zx_encode_graph(const ZxProgram *p, ZxRuntime *runtime, ZxValue android) {
  PrunedProgram *pruned = prune_program(p);
  if (pruned) {
    p = &pruned->program;
  }
  uint32_t scoped[3] = {0};
  uint32_t *mime = slots(p->resource_count), *imports[3], interface[3] = {0}, abi = 0,
           import_count = 0;
  for (int i = 0; i < 3; i++) {
    imports[i] = slots(p->string_count);
  }
  Graph graph = {0}, *g = &graph;
  /* Rev 2 marks images that carry the public type descriptor table. Header
     revision and table emission must agree on this one predicate: a rev-1
     reader never reads the table's count word, so emitting it under rev 1
     shifts every table after it by one word. */
  int typed = p->descriptor_words > 0;
  push(g, zx_image_word((const unsigned char *)ZX_IMAGE_MAGIC));
  push(g, typed ? ZX_IMAGE_REV_TYPES : ZX_IMAGE_VERSION);
  push(g, 0);
  push(g, 0);
  uint32_t *literals = slots(p->string_count), *signatures = slots(p->function_count);
  Linkage link = {.program = p, .next = p->function_count};
  for (int i = 0; i < 2; i++) {
    link.accessors[i] = calloc(p->module_count, sizeof(uint32_t *));
    if (!link.accessors[i]) {
      zx_error("out of memory");
    }
  }
  uint32_t bytes = 0;
  link.bindings = calloc(p->module_count, sizeof *link.bindings);
  if (!link.bindings) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < p->module_count; i++) {
    link.bindings[i] = private_bindings(p, i);
  }
  uint32_t *packs = slots(p->function_count);
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *fn = &p->functions[i];
    if (fn->result == ZX_RESULT_PACK) {
      packs[i] = 1;
    }
    for (uint32_t j = 0; j < fn->length; j++) {
      if (!packs[i] && fn->code[j].op == ZX_OP_VARARGS) {
        if (fn->arity) {
          zx_error("ZX01 invalid variadic function");
        }
        packs[i] = 2;
      }
      const ZxInstruction *op = &fn->code[j];
      check_binding(&link, i, op);
      if (op->op == ZX_OP_GLOBAL_SET) {
        accessor(&link, fn->module, op->args[0], op->args[1], 1);
      }
      if (op->op == ZX_OP_GLOBAL_GET) {
        accessor(&link, fn->module, op->args[1], op->args[2], 0);
      }
      int id = zx03_interface(fn->code[j].op);
      if (id >= 0) {
        uint32_t *slot = &imports[id][fn->code[j].args[1]];
        if (!*slot) {
          *slot = 1;
          interface[id] = 1;
          import_count++;
        }
      }
      if (fn->code[j].op == ZX_OP_LUA_STRING) {
        literals[fn->code[j].args[1]] = 1;
      }
    }
  }
  size_t table = g->size;
  push(g, p->string_count);
  for (uint32_t i = 0; i < p->string_count; i++) {
    ZxHeap *s = p->strings[i].heap;
    push(g, s->length);
    for (size_t j = 0; j < s->length; j += 2) {
      push(g, s->text[j] | (j + 1 < s->length ? (uint32_t)s->text[j + 1] << 16 : 0));
    }
    if (literals[i]) {
      bytes++;
    }
  }
  if (import_count) {
    abi = intern_ascii(g, p, "1", table);
    for (int i = 0; i < 3; i++) {
      if (interface[i]) {
        interface[i] = intern_ascii(g, p, zx03_interfaces[i], table);
        if (i && android.type == ZX_OBJECT) {
          for (uint32_t j = 0; j < p->string_count; j++) {
            if (imports[i][j] &&
                zx_get(runtime, android, p->strings[j]).type != ZX_VOID) {
              if (!scoped[i]) {
                scoped[i] = intern_ascii(g, p, zx03_android_interfaces[i], table);
              }
              imports[i][j] = 2;
            }
          }
        }
      }
    }
  }
  for (uint32_t i = 0; i < p->resource_count; i++) {
    uint32_t j = 0;
    while (j < i && strcmp(p->resources[i].mime, p->resources[j].mime)) {
      j++;
    }
    mime[i] = j < i ? mime[j] : intern_ascii(g, p, p->resources[i].mime, table);
  }
  push(g, bytes + p->resource_count);
  bytes = 0;
  for (uint32_t i = 0; i < p->string_count; i++) {
    if (literals[i]) {
      literals[i] = bytes++;
      ZxHeap *s = p->strings[i].heap;
      push(g, s->length);
      for (size_t j = 0; j < s->length; j += 4) {
        uint32_t bits = 0;
        for (size_t k = 0; k < 4 && j + k < s->length; k++) {
          if (s->text[j + k] > 255) {
            zx_error("ZX01 invalid byte literal");
          }
          bits |= (uint32_t)s->text[j + k] << (8 * k);
        }
        push(g, bits);
      }
    }
  }
  uint32_t payload_base = bytes;
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *r = &p->resources[i];
    if (r->length > UINT32_MAX) {
      zx_error("ZX01 resource too large");
    }
    push(g, r->length);
    for (size_t j = 0; j < r->length; j += 4) {
      uint32_t bits = 0;
      for (size_t k = 0; k < 4 && j + k < r->length; k++) {
        bits |= (uint32_t)r->bytes[j + k] << (8 * k);
      }
      push(g, bits);
    }
  }
  uint32_t packed = NONE;
  size_t sig_count = g->size;
  push(g, 0);
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *fn = &p->functions[i];
    int init = initializer(p, i), pack = init ? 0 : packs[i];
    if (init && (fn->result == ZX_RESULT_ASYNC || fn->arity ||
                 fn->captures != (fn->result == ZX_RESULT_PACK))) {
      zx_error("ZX01 unsupported calling convention");
    }
    uint32_t j = 0;
    for (; j < i; j++) {
      const ZxFunction *other = &p->functions[j];
      int same = init == initializer(p, j) &&
                 (init ||
                  ((fn->result == ZX_RESULT_ASYNC) ==
                       (other->result == ZX_RESULT_ASYNC) &&
                   packs[j] == (uint32_t)pack && other->arity == fn->arity &&
                   typed_result(other) == typed_result(fn) &&
                   !memcmp(other->parameters, fn->parameters, fn->arity)));
      /* The mapped entry and signature types include the exact typed
         parameter member, so two functions share a signature only when that
         member agrees too. */
      for (uint32_t k = 0; same && k < fn->arity; k++) {
        same = typed_parameter(other, k) == typed_parameter(fn, k);
      }
      if (same) {
        break;
      }
    }
    if (j < i) {
      signatures[i] = signatures[j];
      continue;
    }
    signatures[i] = g->words[sig_count]++;
    if (pack == 1) {
      packed = signatures[i];
    }
    uint32_t n = pack ? 1 : fn->arity;
    push(g, n);
    for (uint32_t k = 0; k < n; k++) {
      push(g, parameter(fn, k));
    }
    push(g, init ? V3_VOID : typed_result(fn));
    push(g, fn->result == ZX_RESULT_ASYNC ? 3 : pack);
  }
  if (import_count && packed == NONE) {
    packed = g->words[sig_count]++;
    push(g, 1);
    push(g, V3_DYN);
    push(g, V3_DYN);
    push(g, 1);
  }
  uint32_t access_sig[2] = {NONE, NONE};
  for (int set = 0; set < 2; set++) {
    if (link.count[set]) {
      for (uint32_t i = 0; i < p->function_count; i++) {
        if (!set && !packs[i] && p->functions[i].result != ZX_RESULT_ASYNC &&
            !initializer(p, i) && !p->functions[i].arity) {
          access_sig[set] = signatures[i];
          break;
        }
      }
      if (access_sig[set] == NONE) {
        access_sig[set] = g->words[sig_count]++;
        push(g, set);
        if (set) {
          push(g, V3_DYN);
        }
        push(g, set ? V3_VOID : V3_DYN);
        push(g, 0);
      }
    }
  }
  /* The public type descriptor table, parsed by the same reader walk that
     takes the signatures table. Rev 1 images carry no table at all. */
  if (typed) {
    push(g, p->descriptor_count);
    for (uint32_t i = 0; i < p->descriptor_words; i++) {
      push(g, p->descriptors[i]);
    }
  }
  push(g, import_count);
  uint32_t id = 0;
  for (int i = 0; i < 3; i++) {
    for (uint32_t j = 0; j < p->string_count; j++) {
      if (imports[i][j]) {
        push(g, imports[i][j] == 2 ? scoped[i] : interface[i]);
        imports[i][j] = ++id;
        push(g, j);
        push(g, abi);
        push(g, packed);
      }
    }
  }
  push(g, p->module_count);
  for (uint32_t i = 0; i < p->module_count; i++) {
    const ZxModule *m = &p->modules[i];
    push(g, m->id);
    push(g, m->init);
    /* Retain the linker's total initializer order as dependency edges. */
    push(g, i ? 1 : 0);
    if (i) {
      push(g, i - 1);
    }
    push(g, m->slots);
    for (uint32_t j = 0; j < m->slots; j++) {
      push(g, m->types && m->types[j] ? m->types[j] : V3_DYN);
    }
    push(g, m->export_count);
    for (uint32_t j = 0; j < m->export_count; j++) {
      ZxExport *e = &m->exports[j];
      push(g, e->name);
      push(g, e->slot);
      push(g, e->descriptor);
    }
  }
  /* Number adapters in the same stable order used for body emission. */
  link.next = p->function_count;
  for (int set = 0; set < 2; set++) {
    for (uint32_t i = 0; i < p->module_count; i++) {
      uint32_t *map = link.accessors[set][i];
      if (map) {
        for (uint32_t k = 0; k < p->modules[i].slots; k++) {
          if (map[k]) {
            map[k] = ++link.next;
          }
        }
      }
    }
  }
  push(g, link.next);
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *fn = &p->functions[i];
    int init = initializer(p, i);
    push(g, fn->module);
    push(g, fn->name);
    push(g, signatures[i]);
    push(g, init ? 0 : fn->captures);
    Lower lower = {.fn = fn,
                   .out = g,
                   .link = &link,
                   .imports = imports,
                   .init = init,
                   .packs = packs,
                   .pack = packs[i]};
    lower_function(&lower, literals);
  }
  for (int set = 0; set < 2; set++) {
    for (uint32_t i = 0; i < p->module_count; i++) {
      uint32_t *map = link.accessors[set][i];
      if (!map) {
        continue;
      }
      for (uint32_t k = 0; k < p->modules[i].slots; k++) {
        if (map[k]) {
          push(g, i);
          push(g, p->modules[i].id);
          push(g, access_sig[set]);
          push(g, 0);
          push(g, 1);
          push(g, set);
          if (set) {
            push(g, V3_DYN);
          }
          push(g, 2);
          push(g, zx_instruction_header(set ? V3_GLOBAL_SET : V3_GLOBAL_GET,
                                        set ? V3_VOID : V3_DYN, 2 + set));
          push(g, i);
          push(g, k);
          if (set) {
            push(g, 0);
          }
          push(g, zx_instruction_header(V3_RETURN, V3_VOID, !set));
          if (!set) {
            push(g, 0);
          }
        }
      }
      free(map);
    }
    free(link.accessors[set]);
  }
  for (uint32_t i = 0; i < p->module_count; i++) {
    free(link.bindings[i]);
  }
  free(link.bindings);
  free(link.operands.words);
  free(link.scratch.words);
  free(packs);
  free(signatures);
  free(literals);
  for (int i = 0; i < 3; i++) {
    free(imports[i]);
  }
  push(g, p->resource_count);
  for (uint32_t i = 0; i < p->resource_count; i++) {
    push(g, mime[i]);
    push(g, payload_base + i);
  }
  free(mime);
  push(g, p->root);
  push(g, p->entry);
  push(g, p->view);
  push(g, 0);
  g->words[2] = g->size * 4;
  unsigned char *data = (unsigned char *)g->words;
  for (size_t i = 0; i < g->size; i++) {
    uint32_t x = g->words[i];
    for (int j = 0; j < 4; j++) {
      data[4 * i + j] = x >> (8 * j);
    }
  }
  ZxRuntime verifier = {0};
  zx_load(&verifier, data, g->size * 4);
  zx_dispose(&verifier);
  free_pruned_program(pruned);
  return (CompilerImage){data, g->size * 4, g->capacity * 4};
}
