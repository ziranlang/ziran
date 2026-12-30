/* Reads and checks WebAssembly modules. The checks of the standard run once over each
 * function and leave code for dom_wasm_run.h: words of 32 bits, an operation and then
 * its operands, in which every branch knows where it goes and how high the stack is
 * there. */
#include <setjmp.h>

enum {
  WT_NONE,           /* A value of any type, after code that cannot be reached. */
  WT_EXTERN_SET = 1, /* References that are not null. */
  WT_FUNC_SET = 2,
  WT_VOID = 0x40,
  WT_EXTERN = 0x6f,
  WT_FUNC = 0x70,
  WT_V128 = 0x7b,
  WT_F64,
  WT_F32,
  WT_I64,
  WT_I32
};

/* Operations of the code that no byte of a module has. */
enum {
  WI_JUMP = 0x100, /* to */
  WI_JUMP_IF_NOT,  /* to */
  WI_BRANCH,       /* to, values, height */
  WI_BRANCH_IF,
  WI_BRANCH_TABLE, /* count, then a branch for each and for the others */
  WI_RETURN,
  WI_PREFIXED = 0x200
};

typedef struct {
  uint32_t parameters, results;
  uint8_t *types; /* The parameters and then the results. */
} WasmType;

typedef struct {
  uint32_t least, most;
  int limited, shared;
  uint8_t type;
} WasmLimits;

typedef struct {
  uint8_t type, changes;
} WasmGlobalType;

typedef struct {
  char *module, *name;
  size_t module_length, name_length;
  uint8_t kind;
  uint32_t index; /* In the space of its kind. */
} WasmName;

typedef struct {
  uint32_t type, locals, highest, *code;
  size_t from, to;
} WasmBody;

/* Where a segment goes: at the value of a constant expression, or -1 for a passive one
 * and -2 for one that only declares its functions. */
typedef struct {
  int64_t place;
  size_t from, to; /* The bytes, or the expressions. */
  size_t at;       /* The expression that gives the place. */
  uint32_t count, table;
  uint8_t type, expressions;
} WasmSegment;

typedef struct {
  char *name;
  size_t name_length, from, to;
} WasmSection;

enum { WASM_FUNCTIONS, WASM_TABLES, WASM_MEMORIES, WASM_GLOBALS, WASM_TAGS };

typedef struct {
  uint8_t *bytes;
  size_t size;
  WasmType *types;
  WasmName *imports, *exports;
  uint32_t *functions; /* The type of each, the imported ones first. */
  WasmBody *bodies;
  WasmLimits *tables, *memories;
  WasmGlobalType *globals;
  size_t *global_values;
  WasmSegment *elements, *data;
  WasmSection *sections;
  uint8_t *declared; /* The functions that code may refer to. */
  uint32_t type_count, import_count, export_count, function_count, body_count,
      table_count, memory_count, global_count, element_count, data_count, section_count,
      imported[4], start;
  int has_start, said_data;
  uint32_t data_said;
} WasmModule;

typedef struct {
  uint8_t operation, unreachable;
  uint32_t type; /* The block type, see block_type(). */
  uint32_t height, start, patches, otherwise;
} WasmBlock;

typedef struct {
  WasmModule *module;
  const uint8_t *at, *end;
  jmp_buf failed;
  char message[160];

  /* Of the function that is checked. */
  uint8_t *stack, *locals;
  uint32_t height, room, highest, local_count;
  WasmBlock *blocks;
  uint32_t depth, block_room;
  uint32_t *code;
  size_t length, code_room;
} WasmReader;

static _Noreturn void wasm_bad(WasmReader *w, const char *format, ...) {
  va_list args;
  va_start(args, format);
  int n = vsnprintf(w->message, sizeof w->message, format, args);
  va_end(args);
  if (n > 0 && (size_t)n < sizeof w->message) {
    snprintf(w->message + n, sizeof w->message - (size_t)n, " @+%zu",
             (size_t)(w->at - w->module->bytes));
  }
  longjmp(w->failed, 1);
}

static void *wasm_room(WasmReader *w, size_t count, size_t size) {
  void *p = calloc(count + 1, size);
  if (!p) {
    wasm_bad(w, "out of memory");
  }
  return p;
}

static uint8_t wasm_byte(WasmReader *w) {
  if (w->at >= w->end) {
    wasm_bad(w, "unexpected end");
  }
  return *w->at++;
}

static uint64_t wasm_leb(WasmReader *w, int bits, int is_signed) {
  uint64_t value = 0;
  int shift = 0;
  uint8_t byte;
  do {
    byte = wasm_byte(w);
    if (shift >= bits) {
      wasm_bad(w, "a number is too long");
    }
    if (shift + 7 > bits) {
      int left = bits - shift;
      uint8_t extra = (uint8_t)((byte & 0x7f) >> (is_signed ? left - 1 : left));
      if ((byte & 0x80) || (extra && !(is_signed && extra == (0x7f >> (left - 1))))) {
        wasm_bad(w, "a number is too large");
      }
    }
    value |= (uint64_t)(byte & 0x7f) << shift;
    shift += 7;
  } while (byte & 0x80);
  if (is_signed && shift < 64 && (byte & 0x40)) {
    value |= ~0ull << shift;
  }
  return value;
}

static uint32_t wasm_u32(WasmReader *w) {
  return (uint32_t)wasm_leb(w, 32, 0);
}

static uint32_t wasm_count(WasmReader *w, uint32_t limit, const char *what) {
  uint32_t count = wasm_u32(w);
  if (count > limit || count > (size_t)(w->end - w->at)) {
    wasm_bad(w, "%u is too large a number of %s", count, what);
  }
  return count;
}

static uint32_t wasm_place(WasmReader *w, uint32_t count, const char *what) {
  uint32_t index = wasm_u32(w);
  if (index >= count) {
    wasm_bad(w, "there is no %s %u", what, index);
  }
  return index;
}

static int wasm_reference(int type) {
  return type == WT_FUNC || type == WT_EXTERN || type == WT_EXTERN_SET ||
         type == WT_FUNC_SET;
}

static uint8_t wasm_reference_type(WasmReader *w, uint8_t byte) {
  if (byte == 0x63 || byte == 0x64) {
    uint8_t heap = wasm_byte(w);
    if (heap == WT_EXTERN || heap == WT_FUNC) {
      return byte == 0x63 ? heap : heap == WT_EXTERN ? WT_EXTERN_SET : WT_FUNC_SET;
    }
  } else if (byte == WT_EXTERN || byte == WT_FUNC) {
    return byte;
  }
  wasm_bad(w, "invalid reference type 0x%x", byte);
}

static uint8_t wasm_value_type(WasmReader *w) {
  uint8_t byte = wasm_byte(w);
  return byte >= WT_V128 && byte <= WT_I32 ? byte : wasm_reference_type(w, byte);
}

static int wasm_fits(int type, int wanted) {
  return type == wanted || !type || !wanted ||
         (type == WT_EXTERN_SET && wanted == WT_EXTERN) ||
         (type == WT_FUNC_SET && wanted == WT_FUNC);
}

static WasmLimits wasm_limits(WasmReader *w, int table) {
  WasmLimits limits = {.type = table ? wasm_reference_type(w, wasm_byte(w)) : 0};
  uint8_t flags = wasm_byte(w);
  if (flags > (table ? 1 : 3)) {
    wasm_bad(w, "invalid limits flags 0x%x", flags);
  }
  limits.limited = flags & 1;
  limits.shared = flags >> 1;
  limits.least = wasm_u32(w);
  limits.most = limits.limited ? wasm_u32(w) : UINT32_MAX;
  uint32_t top = table ? 10000000 : 65536;
  if (limits.least > top || (!table && limits.limited && limits.most > top)) {
    wasm_bad(w, "the limits of a %s are too large", table ? "table" : "memory");
  }
  if (limits.most < limits.least) {
    wasm_bad(w, "the maximum is below the initial size");
  }
  if (limits.shared && !limits.limited) {
    wasm_bad(w, "a shared memory needs a maximum");
  }
  return limits;
}

static WasmGlobalType wasm_global_type(WasmReader *w) {
  WasmGlobalType type = {.type = wasm_value_type(w)};
  type.changes = wasm_byte(w);
  if (type.changes > 1) {
    wasm_bad(w, "invalid mutability 0x%x", type.changes);
  }
  return type;
}

/* A name in UTF-8, as text with a zero at its end. */
static char *wasm_text(WasmReader *w, size_t *length) {
  uint32_t size = wasm_u32(w);
  if (size > (size_t)(w->end - w->at)) {
    wasm_bad(w, "a name is longer than its section");
  }
  for (uint32_t i = 0; i < size;) {
    uint8_t c = w->at[i];
    int more = c < 0x80                ? 0
               : c >= 0xc2 && c < 0xe0 ? 1
               : (c & 0xf0) == 0xe0    ? 2
               : c >= 0xf0 && c < 0xf5 ? 3
                                       : -1;
    uint32_t point = more == 1 ? c & 0x1f : more == 2 ? c & 0x0f : c & 0x07;
    int right = more >= 0 && i + (uint32_t)more < size;
    for (int k = 1; right && k <= more; k++) {
      right = (w->at[i + (uint32_t)k] & 0xc0) == 0x80;
      point = point << 6 | (w->at[i + (uint32_t)k] & 0x3f);
    }
    if (!right ||
        (more == 2 && (point < 0x800 || (point >= 0xd800 && point < 0xe000))) ||
        (more == 3 && (point < 0x10000 || point > 0x10ffff))) {
      wasm_bad(w, "a name is not UTF-8");
    }
    i += (uint32_t)more + 1;
  }
  char *text = wasm_room(w, size, 1);
  memcpy(text, w->at, size);
  w->at += size;
  *length = size;
  return text;
}

/* Code. */

static size_t wasm_emit(WasmReader *w, uint32_t word) {
  if (w->length == w->code_room) {
    size_t room = w->code_room ? w->code_room * 2 : 64;
    uint32_t *grown = realloc(w->code, room * sizeof *grown);
    if (!grown) {
      wasm_bad(w, "out of memory");
    }
    w->code = grown;
    w->code_room = room;
  }
  w->code[w->length] = word;
  return w->length++;
}

static void wasm_push(WasmReader *w, int type) {
  if (w->height == w->room) {
    uint32_t room = w->room ? w->room * 2 : 64;
    uint8_t *grown = realloc(w->stack, room);
    if (!grown) {
      wasm_bad(w, "out of memory");
    }
    w->stack = grown;
    w->room = room;
  }
  w->stack[w->height++] = (uint8_t)type;
  w->highest = w->height > w->highest ? w->height : w->highest;
}

static const char *wasm_type_name(int type) {
  return type == WT_I32          ? "i32"
         : type == WT_I64        ? "i64"
         : type == WT_F32        ? "f32"
         : type == WT_F64        ? "f64"
         : type == WT_V128       ? "v128"
         : type == WT_EXTERN     ? "externref"
         : type == WT_FUNC       ? "funcref"
         : type == WT_EXTERN_SET ? "(ref extern)"
         : type == WT_FUNC_SET   ? "(ref func)"
                                 : "any type";
}

/* Takes a value of TYPE, or of any type for WT_NONE, and says what it was. */
static int wasm_pop(WasmReader *w, int type) {
  WasmBlock *block = &w->blocks[w->depth - 1];
  if (w->height == block->height) {
    if (block->unreachable) {
      return type;
    }
    wasm_bad(w, "a value of type %s is missing", wasm_type_name(type));
  }
  int found = w->stack[--w->height];
  if (!wasm_fits(found, type)) {
    wasm_bad(w, "expected type %s, found type %s", wasm_type_name(type),
             wasm_type_name(found));
  }
  return found ? found : type;
}

/* The types that a block takes and gives. TYPE is a type of the module, or the only
 * result above 0x80000000. */
static const uint8_t *block_types(WasmReader *w, uint32_t type, int results,
                                  uint32_t *count) {
  static const uint8_t single[128] = {[WT_EXTERN_SET] = WT_EXTERN_SET,
                                      [WT_FUNC_SET] = WT_FUNC_SET,
                                      [WT_EXTERN] = WT_EXTERN,
                                      [WT_FUNC] = WT_FUNC,
                                      [WT_V128] = WT_V128,
                                      [WT_F64] = WT_F64,
                                      [WT_F32] = WT_F32,
                                      [WT_I64] = WT_I64,
                                      [WT_I32] = WT_I32};
  if (type >> 31) {
    type &= 0x7f;
    *count = results && type != WT_VOID;
    return &single[type];
  }
  const WasmType *t = &w->module->types[type];
  *count = results ? t->results : t->parameters;
  return t->types + (results ? t->parameters : 0);
}

static uint32_t block_type(WasmReader *w) {
  const uint8_t *start = w->at;
  uint8_t byte = wasm_byte(w);
  if (byte == WT_VOID) {
    return 0x80000000u | byte;
  }
  if ((byte >= WT_V128 && byte <= WT_I32) || byte == WT_EXTERN || byte == WT_FUNC ||
      byte == 0x63 || byte == 0x64) {
    w->at = start;
    return 0x80000000u | wasm_value_type(w);
  }
  w->at = start;
  int64_t index = (int64_t)wasm_leb(w, 33, 1);
  if (index < 0 || index >= w->module->type_count) {
    wasm_bad(w, "there is no block type %lld", (long long)index);
  }
  return (uint32_t)index;
}

static void wasm_pops(WasmReader *w, const uint8_t *types, uint32_t count) {
  for (uint32_t i = count; i--;) {
    wasm_pop(w, types[i]);
  }
}

static void wasm_pushes(WasmReader *w, const uint8_t *types, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) {
    wasm_push(w, types[i]);
  }
}

static void wasm_block(WasmReader *w, uint8_t operation, uint32_t type) {
  if (w->depth == w->block_room) {
    uint32_t room = w->block_room ? w->block_room * 2 : 16;
    WasmBlock *grown = realloc(w->blocks, room * sizeof *grown);
    if (!grown) {
      wasm_bad(w, "out of memory");
    }
    w->blocks = grown;
    w->block_room = room;
  }
  w->blocks[w->depth++] = (WasmBlock){.operation = operation,
                                      .type = type,
                                      .height = w->height,
                                      .start = (uint32_t)w->length};
  uint32_t count;
  const uint8_t *types = block_types(w, type, 0, &count);
  wasm_pushes(w, types, count);
}

static void wasm_unreachable(WasmReader *w) {
  WasmBlock *block = &w->blocks[w->depth - 1];
  w->height = block->height;
  block->unreachable = 1;
}

/* What a branch to the block at DEPTH takes along. */
static const uint8_t *label_types(WasmReader *w, uint32_t depth, uint32_t *count) {
  if (depth >= w->depth) {
    wasm_bad(w, "invalid branch depth %u", depth);
  }
  const WasmBlock *block = &w->blocks[w->depth - 1 - depth];
  return block_types(w, block->type, block->operation != 0x03, count);
}

/* Writes where a branch goes. The words of one that goes forward are a list until the
 * end of the block is known. */
static void wasm_target(WasmReader *w, uint32_t depth, int whole) {
  WasmBlock *block = &w->blocks[w->depth - 1 - depth];
  if (block->operation == 0x03) {
    wasm_emit(w, block->start);
  } else {
    block->patches = (uint32_t)wasm_emit(w, block->patches);
  }
  if (whole) {
    uint32_t count;
    label_types(w, depth, &count);
    wasm_emit(w, count);
    wasm_emit(w, block->height);
  }
}

static void wasm_patch(WasmReader *w, uint32_t patches) {
  while (patches) {
    uint32_t next = w->code[patches];
    w->code[patches] = (uint32_t)w->length;
    patches = next;
  }
}

/* Places in memory: the alignment, which only helps, and the distance. */
static void wasm_memory_place(WasmReader *w, uint32_t most) {
  if (!w->module->memory_count) {
    wasm_bad(w, "there is no memory");
  }
  uint32_t align = wasm_u32(w);
  if (align > most) {
    wasm_bad(w, "the alignment %u is larger than the access", align);
  }
  wasm_emit(w, wasm_u32(w));
}

static void wasm_needs_memory(WasmReader *w) {
  if (wasm_byte(w)) {
    wasm_bad(w, "only memory 0 is supported");
  }
  if (!w->module->memory_count) {
    wasm_bad(w, "there is no memory");
  }
}

static uint32_t wasm_function_place(WasmReader *w) {
  return wasm_place(w, w->module->function_count, "function");
}

/* The operations that only take and give numbers: the types they take, `:`, and what
 * they give. i is i32, l is i64, f is f32 and d is f64. */
static const char *number_types(uint8_t op) {
  return op == 0x45   ? "i:i"
         : op <= 0x4f ? "ii:i"
         : op == 0x50 ? "l:i"
         : op <= 0x5a ? "ll:i"
         : op <= 0x60 ? "ff:i"
         : op <= 0x66 ? "dd:i"
         : op <= 0x69 ? "i:i"
         : op <= 0x78 ? "ii:i"
         : op <= 0x7b ? "l:l"
         : op <= 0x8a ? "ll:l"
         : op <= 0x91 ? "f:f"
         : op <= 0x98 ? "ff:f"
         : op <= 0x9f ? "d:d"
         : op <= 0xa6 ? "dd:d"
         : op == 0xa7 ? "l:i"
         : op <= 0xa9 ? "f:i"
         : op <= 0xab ? "d:i"
         : op <= 0xad ? "i:l"
         : op <= 0xaf ? "f:l"
         : op <= 0xb1 ? "d:l"
         : op <= 0xb3 ? "i:f"
         : op <= 0xb5 ? "l:f"
         : op == 0xb6 ? "d:f"
         : op <= 0xb8 ? "i:d"
         : op <= 0xba ? "l:d"
         : op == 0xbb ? "f:d"
         : op == 0xbc ? "f:i"
         : op == 0xbd ? "d:l"
         : op == 0xbe ? "i:f"
         : op == 0xbf ? "l:d"
         : op <= 0xc1 ? "i:i"
                      : "l:l";
}

static int number_type(char letter) {
  return letter == 'i'   ? WT_I32
         : letter == 'l' ? WT_I64
         : letter == 'f' ? WT_F32
                         : WT_F64;
}

static void wasm_numbers(WasmReader *w, const char *types) {
  const char *middle = strchr(types, ':');
  for (const char *at = middle; at-- > types;) {
    wasm_pop(w, number_type(*at));
  }
  wasm_push(w, number_type(middle[1]));
}

static void wasm_prefixed(WasmReader *w) {
  WasmModule *m = w->module;
  uint32_t op = wasm_u32(w);
  static const char *const convert[] = {"f:i", "f:i", "d:i", "d:i",
                                        "f:l", "f:l", "d:l", "d:l"};
  if (op > 17) {
    wasm_bad(w, "invalid numeric opcode 0xfc%02x", op);
  }
  wasm_emit(w, WI_PREFIXED + op);
  if (op < 8) {
    wasm_numbers(w, convert[op]);
    return;
  }
  uint32_t a = 0, b = 0;
  if (op == 8 || op == 9) { /* memory.init, data.drop */
    if (!m->said_data) {
      wasm_bad(w, "the module does not say how many data segments it has");
    }
    a = wasm_place(w, m->data_said, "data segment");
    if (op == 8) {
      wasm_needs_memory(w);
    }
  } else if (op == 10 || op == 11) { /* memory.copy, memory.fill */
    wasm_needs_memory(w);
    if (op == 10) {
      wasm_needs_memory(w);
    }
  } else if (op == 12 || op == 13) { /* table.init, elem.drop */
    a = wasm_place(w, m->element_count, "element segment");
    if (op == 12) {
      b = wasm_place(w, m->table_count, "table");
      if (!wasm_fits(m->elements[a].type, m->tables[b].type)) {
        wasm_bad(w, "the types of the table and the segment differ");
      }
    }
  } else { /* table.copy, table.grow, table.size, table.fill */
    a = wasm_place(w, m->table_count, "table");
    if (op == 14) {
      b = wasm_place(w, m->table_count, "table");
      if (!wasm_fits(m->tables[b].type, m->tables[a].type)) {
        wasm_bad(w, "the types of the tables differ");
      }
    }
  }
  wasm_emit(w, a);
  wasm_emit(w, b);
  if (op == 15 || op == 17) {
    wasm_pop(w, WT_I32);
    wasm_pop(w, m->tables[a].type);
    if (op == 17) {
      wasm_pop(w, WT_I32);
    } else {
      wasm_push(w, WT_I32);
    }
  } else if (op == 16) {
    wasm_push(w, WT_I32);
  } else if (op != 9 && op != 13) {
    for (int i = 0; i < 3; i++) {
      wasm_pop(w, WT_I32);
    }
  }
}

static void wasm_call_type(WasmReader *w, uint32_t type, int last) {
  const WasmType *t = &w->module->types[type];
  wasm_pops(w, t->types, t->parameters);
  if (!last) {
    wasm_pushes(w, t->types + t->parameters, t->results);
    return;
  }
  uint32_t count;
  const uint8_t *types = block_types(w, w->blocks[0].type, 1, &count);
  int same = count == t->results;
  for (uint32_t i = 0; same && i < count; i++) {
    same = wasm_fits(t->types[t->parameters + i], types[i]);
  }
  if (!same) {
    wasm_bad(w, "a tail call has other results than its function");
  }
  wasm_unreachable(w);
}

/* Checks one operation and writes its code. */
static void wasm_operation(WasmReader *w, uint8_t op) {
  WasmModule *m = w->module;
  uint32_t count, index;
  const uint8_t *types;
  if (op >= 0x45 && op <= 0xc4) {
    wasm_emit(w, op);
    wasm_numbers(w, number_types(op));
    return;
  }
  if (op >= 0x28 && op <= 0x3e) {
    static const char kinds[] = "ilfdiiiillllll";
    static const uint8_t sizes[] = {2, 3, 2, 3, 0, 0, 1, 1, 0, 0, 1, 1,
                                    2, 2, 2, 3, 2, 3, 0, 1, 0, 1, 2};
    static const char stored[] = "ilfdiilll";
    int store = op >= 0x36;
    int type = number_type(store ? stored[op - 0x36] : kinds[op - 0x28]);
    wasm_emit(w, op);
    wasm_memory_place(w, sizes[op - 0x28]);
    if (store) {
      wasm_pop(w, type);
    }
    wasm_pop(w, WT_I32);
    if (!store) {
      wasm_push(w, type);
    }
    return;
  }
  switch (op) {
  case 0x00:
    wasm_emit(w, op);
    wasm_unreachable(w);
    return;
  case 0x01:
    return;
  case 0x02:
  case 0x03:
  case 0x04: {
    uint32_t type = block_type(w);
    uint32_t otherwise = 0;
    if (op == 0x04) {
      wasm_pop(w, WT_I32);
      wasm_emit(w, WI_JUMP_IF_NOT);
      otherwise = (uint32_t)wasm_emit(w, 0);
    }
    types = block_types(w, type, 0, &count);
    wasm_pops(w, types, count);
    wasm_block(w, op, type);
    w->blocks[w->depth - 1].otherwise = otherwise;
    return;
  }
  case 0x05:
  case 0x0b: {
    WasmBlock *block = &w->blocks[w->depth - 1];
    types = block_types(w, block->type, 1, &count);
    wasm_pops(w, types, count);
    if (w->height != block->height) {
      wasm_bad(w, "there are %u extra values at the end of a block",
               w->height - block->height);
    }
    if (op == 0x05) {
      if (block->operation != 0x04) {
        wasm_bad(w, "else without if");
      }
      wasm_emit(w, WI_JUMP);
      block->patches = (uint32_t)wasm_emit(w, block->patches);
      wasm_patch(w, block->otherwise);
      block->otherwise = 0;
      block->operation = op;
      block->unreachable = 0;
      types = block_types(w, block->type, 0, &count);
      wasm_pushes(w, types, count);
      return;
    }
    if (block->operation == 0x04) { /* Without else the values stay as they are. */
      uint32_t given;
      const uint8_t *before = block_types(w, block->type, 0, &given);
      if (given != count || memcmp(before, types, count)) {
        wasm_bad(w, "an if without else does not give what it takes");
      }
    }
    wasm_patch(w, block->otherwise);
    wasm_patch(w, block->patches);
    w->depth--;
    if (!w->depth) {
      wasm_emit(w, WI_RETURN);
      wasm_emit(w, count);
      return;
    }
    wasm_pushes(w, types, count);
    return;
  }
  case 0x0c:
  case 0x0d:
    index = wasm_u32(w);
    if (op == 0x0d) {
      wasm_pop(w, WT_I32);
    }
    types = label_types(w, index, &count);
    wasm_pops(w, types, count);
    wasm_emit(w, op == 0x0c ? WI_BRANCH : WI_BRANCH_IF);
    wasm_target(w, index, 1);
    if (op == 0x0c) {
      wasm_unreachable(w);
    } else {
      wasm_pushes(w, types, count);
    }
    return;
  case 0x0e: {
    uint32_t targets = wasm_count(w, 65520, "branch targets"), wanted = 0;
    wasm_pop(w, WT_I32);
    wasm_emit(w, WI_BRANCH_TABLE);
    wasm_emit(w, targets);
    const uint8_t *start = w->at;
    for (uint32_t i = 0; i < targets; i++) {
      wasm_u32(w);
    }
    label_types(w, wasm_u32(w), &wanted);
    w->at = start;
    uint8_t kept[1000];
    for (uint32_t i = 0; i <= targets; i++) {
      index = wasm_u32(w);
      types = label_types(w, index, &count);
      if (count != wanted) {
        wasm_bad(w, "the branches of a table take different values");
      }
      for (uint32_t k = count; k--;) {
        kept[k] = (uint8_t)wasm_pop(w, types[k]);
      }
      wasm_pushes(w, kept, count);
      wasm_target(w, index, 1);
    }
    wasm_unreachable(w);
    return;
  }
  case 0x0f:
    types = block_types(w, w->blocks[0].type, 1, &count);
    wasm_pops(w, types, count);
    wasm_emit(w, WI_RETURN);
    wasm_emit(w, count);
    wasm_unreachable(w);
    return;
  case 0x10:
  case 0x12:
    index = wasm_function_place(w);
    wasm_emit(w, op);
    wasm_emit(w, index);
    wasm_call_type(w, m->functions[index], op == 0x12);
    return;
  case 0x11:
  case 0x13: {
    index = wasm_place(w, m->type_count, "type");
    uint32_t table = wasm_place(w, m->table_count, "table");
    if (!wasm_fits(m->tables[table].type, WT_FUNC)) {
      wasm_bad(w, "a call goes through a table without functions");
    }
    wasm_pop(w, WT_I32);
    wasm_emit(w, op);
    wasm_emit(w, index);
    wasm_emit(w, table);
    wasm_call_type(w, index, op == 0x13);
    return;
  }
  case 0x1a:
    wasm_pop(w, WT_NONE);
    wasm_emit(w, op);
    return;
  case 0x1b:
  case 0x1c: {
    int type = WT_NONE;
    if (op == 0x1c) {
      if (wasm_u32(w) != 1) {
        wasm_bad(w, "select takes one type");
      }
      type = wasm_value_type(w);
    }
    wasm_pop(w, WT_I32);
    int second = wasm_pop(w, type), first_type = wasm_pop(w, second);
    if (op == 0x1b && (wasm_reference(first_type) || wasm_reference(second))) {
      wasm_bad(w, "select of references needs a type");
    }
    wasm_emit(w, 0x1b);
    wasm_push(w, type ? type : first_type);
    return;
  }
  case 0x20:
  case 0x21:
  case 0x22:
    index = wasm_place(w, w->local_count, "local");
    wasm_emit(w, op);
    wasm_emit(w, index);
    if (op != 0x20) {
      wasm_pop(w, w->locals[index]);
    }
    if (op != 0x21) {
      wasm_push(w, w->locals[index]);
    }
    return;
  case 0x23:
  case 0x24:
    index = wasm_place(w, m->global_count, "global");
    wasm_emit(w, op);
    wasm_emit(w, index);
    if (m->globals[index].type == WT_V128) {
      wasm_bad(w, "vector instructions are not supported");
    }
    if (op == 0x23) {
      wasm_push(w, m->globals[index].type);
    } else {
      if (!m->globals[index].changes) {
        wasm_bad(w, "the global %u cannot change", index);
      }
      wasm_pop(w, m->globals[index].type);
    }
    return;
  case 0x25:
  case 0x26:
    index = wasm_place(w, m->table_count, "table");
    wasm_emit(w, op);
    wasm_emit(w, index);
    if (op == 0x26) {
      wasm_pop(w, m->tables[index].type);
    }
    wasm_pop(w, WT_I32);
    if (op == 0x25) {
      wasm_push(w, m->tables[index].type);
    }
    return;
  case 0x3f:
  case 0x40:
    wasm_needs_memory(w);
    if (op == 0x40) {
      wasm_pop(w, WT_I32);
    }
    wasm_push(w, WT_I32);
    wasm_emit(w, op);
    return;
  case 0x41:
    wasm_emit(w, op);
    wasm_emit(w, (uint32_t)wasm_leb(w, 32, 1));
    wasm_push(w, WT_I32);
    return;
  case 0x42: {
    uint64_t value = wasm_leb(w, 64, 1);
    wasm_emit(w, op);
    wasm_emit(w, (uint32_t)value);
    wasm_emit(w, (uint32_t)(value >> 32));
    wasm_push(w, WT_I64);
    return;
  }
  case 0x43:
  case 0x44: {
    uint32_t words[2] = {0};
    size_t size = op == 0x43 ? 4 : 8;
    if ((size_t)(w->end - w->at) < size) {
      wasm_bad(w, "unexpected end");
    }
    memcpy(words, w->at, size);
    w->at += size;
    wasm_emit(w, op == 0x43 ? 0x41 : 0x42);
    wasm_emit(w, words[0]);
    if (op == 0x44) {
      wasm_emit(w, words[1]);
    }
    wasm_push(w, op == 0x43 ? WT_F32 : WT_F64);
    return;
  }
  case 0xd0: {
    uint8_t heap = wasm_byte(w);
    if (heap != WT_EXTERN && heap != WT_FUNC) {
      wasm_bad(w, "invalid heap type 0x%x", heap);
    }
    wasm_emit(w, op);
    wasm_push(w, heap);
    return;
  }
  case 0xd1:
    if (!wasm_reference(wasm_pop(w, WT_NONE)) && !w->blocks[w->depth - 1].unreachable) {
      wasm_bad(w, "ref.is_null needs a reference");
    }
    wasm_emit(w, op);
    wasm_push(w, WT_I32);
    return;
  case 0xd2:
    index = wasm_function_place(w);
    if (!m->declared[index]) {
      wasm_bad(w, "the function %u is not declared as a reference", index);
    }
    wasm_emit(w, op);
    wasm_emit(w, index);
    wasm_push(w, WT_FUNC_SET);
    return;
  case 0xfc:
    wasm_prefixed(w);
    return;
  case 0xfd:
    wasm_bad(w, "vector instructions are not supported");
  case 0xfe:
    wasm_bad(w, "atomic instructions are not supported");
  default:
    wasm_bad(w, "invalid opcode 0x%x", op);
  }
}

static void wasm_body(WasmReader *w, WasmBody *body) {
  WasmModule *m = w->module;
  const WasmType *type = &m->types[body->type];
  w->at = m->bytes + body->from;
  w->end = m->bytes + body->to;
  w->height = w->highest = w->depth = 0;
  w->length = 0;
  uint32_t groups = wasm_count(w, 50000, "local groups");
  const uint8_t *start = w->at;
  uint64_t locals = type->parameters;
  for (uint32_t i = 0; i < groups; i++) {
    locals += wasm_u32(w);
    wasm_value_type(w);
    if (locals > 50000) {
      wasm_bad(w, "a function has too many locals");
    }
  }
  free(w->locals);
  w->locals = NULL;
  w->locals = wasm_room(w, locals, 1);
  memcpy(w->locals, type->types, type->parameters);
  w->local_count = type->parameters;
  w->at = start;
  for (uint32_t i = 0; i < groups; i++) {
    uint32_t count = wasm_u32(w);
    uint8_t local = wasm_value_type(w);
    if (count && local == WT_V128) {
      wasm_bad(w, "vector instructions are not supported");
    }
    if (count && (local == WT_EXTERN_SET || local == WT_FUNC_SET)) {
      wasm_bad(w, "a local has no first value");
    }
    memset(w->locals + w->local_count, local, count);
    w->local_count += count;
  }
  wasm_emit(w, 0); /* So that no patch is at 0. */
  w->blocks =
      w->blocks ? w->blocks : wasm_room(w, w->block_room = 16, sizeof *w->blocks);
  w->blocks[w->depth++] =
      (WasmBlock){.operation = 0x02, .type = body->type, .start = 1};
  while (w->depth) {
    if (w->at >= w->end) {
      wasm_bad(w, "a function has no end");
    }
    wasm_operation(w, wasm_byte(w));
  }
  if (w->at != w->end) {
    wasm_bad(w, "there is code after the end of a function");
  }
  body->locals = w->local_count - type->parameters;
  body->highest = w->highest;
  body->code = wasm_room(w, w->length, sizeof *body->code);
  memcpy(body->code, w->code, w->length * sizeof *body->code);
}

/* Checks a constant expression that gives TYPE, and says where it starts. GLOBALS is
 * how many of the globals it can read. */
static size_t wasm_constant(WasmReader *w, int type, uint32_t globals) {
  WasmModule *m = w->module;
  size_t start = (size_t)(w->at - m->bytes);
  uint8_t stack[64];
  size_t height = 0;
  for (;;) {
    uint8_t op = wasm_byte(w);
    if (op == 0x0b) {
      break;
    }
    if (height == sizeof stack) {
      wasm_bad(w, "a constant expression is too long");
    }
    if (op == 0x41 || op == 0x42) {
      wasm_leb(w, op == 0x41 ? 32 : 64, 1);
      stack[height++] = op == 0x41 ? WT_I32 : WT_I64;
    } else if (op == 0x43 || op == 0x44 || op == 0xfd) {
      if (op == 0xfd && wasm_u32(w) != 12) {
        wasm_bad(w, "an operation is not constant");
      }
      size_t size = op == 0x43 ? 4 : op == 0x44 ? 8 : 16;
      if ((size_t)(w->end - w->at) < size) {
        wasm_bad(w, "unexpected end");
      }
      w->at += size;
      stack[height++] = op == 0x43 ? WT_F32 : op == 0x44 ? WT_F64 : WT_V128;
    } else if (op == 0x23) {
      uint32_t index = wasm_place(w, globals, "global");
      if (m->globals[index].changes) {
        wasm_bad(w, "a constant expression reads a global that changes");
      }
      stack[height++] = m->globals[index].type;
    } else if (op == 0xd0) {
      uint8_t heap = wasm_byte(w);
      if (heap != WT_EXTERN && heap != WT_FUNC) {
        wasm_bad(w, "invalid heap type 0x%x", heap);
      }
      stack[height++] = heap;
    } else if (op == 0xd2) {
      m->declared[wasm_function_place(w)] = 1;
      stack[height++] = WT_FUNC_SET;
    } else if ((op >= 0x6a && op <= 0x6c) || (op >= 0x7c && op <= 0x7e)) {
      uint8_t wanted = op < 0x70 ? WT_I32 : WT_I64;
      if (height < 2 || stack[height - 1] != wanted || stack[height - 2] != wanted) {
        wasm_bad(w, "a constant expression has a value of the wrong type");
      }
      height--;
    } else {
      wasm_bad(w, "opcode 0x%x is not allowed in constant expressions", op);
    }
  }
  if (height != 1 || !wasm_fits(stack[0], type)) {
    wasm_bad(w, "expected a constant of type %s", wasm_type_name(type));
  }
  return start;
}

static void wasm_add_function(WasmReader *w, uint32_t type) {
  WasmModule *m = w->module;
  uint32_t *grown =
      realloc(m->functions, (m->function_count + 1) * sizeof *m->functions);
  if (!grown) {
    wasm_bad(w, "out of memory");
  }
  m->functions = grown;
  m->functions[m->function_count++] = type;
}

/* Adds an item to one of the lists of a module. */
#define WASM_ADD(list, count, item)                                                    \
  do {                                                                                 \
    void *grown_ = realloc((list), ((size_t)(count) + 1) * sizeof *(list));            \
    if (!grown_) {                                                                     \
      wasm_bad(w, "out of memory");                                                    \
    }                                                                                  \
    (list) = grown_;                                                                   \
    (list)[(count)++] = (item);                                                        \
  } while (0)

static void wasm_read_types(WasmReader *w) {
  WasmModule *m = w->module;
  uint32_t count = wasm_count(w, 1000000, "types");
  m->types = wasm_room(w, count, sizeof *m->types);
  for (uint32_t i = 0; i < count; i++) {
    uint8_t form = wasm_byte(w);
    if (form != 0x60) {
      wasm_bad(w, "the type form 0x%x is not supported", form);
    }
    WasmType *t = &m->types[i];
    t->types = wasm_room(w, 0, 1);
    m->type_count++;
    for (int part = 0; part < 2; part++) {
      uint32_t n = wasm_count(w, 1000, part ? "results" : "parameters");
      uint8_t *grown = realloc(t->types, t->parameters + n + 1);
      if (!grown) {
        wasm_bad(w, "out of memory");
      }
      t->types = grown;
      for (uint32_t k = 0; k < n; k++) {
        t->types[t->parameters + k] = wasm_value_type(w);
      }
      *(part ? &t->results : &t->parameters) = n;
    }
  }
}

static _Noreturn void wasm_unknown_kind(WasmReader *w, uint8_t kind) {
  if (kind == WASM_TAGS) {
    wasm_bad(w, "exceptions are not supported");
  }
  wasm_bad(w, "unknown kind 0x%x", kind);
}

static void wasm_read_imports(WasmReader *w) {
  WasmModule *m = w->module;
  uint32_t count = wasm_count(w, 1000000, "imports");
  m->imports = wasm_room(w, count, sizeof *m->imports);
  for (uint32_t i = 0; i < count; i++) {
    WasmName *item = &m->imports[m->import_count++];
    item->module = wasm_text(w, &item->module_length);
    item->name = wasm_text(w, &item->name_length);
    item->kind = wasm_byte(w);
    if (item->kind == WASM_FUNCTIONS) {
      item->index = m->function_count;
      wasm_add_function(w, wasm_place(w, m->type_count, "type"));
    } else if (item->kind == WASM_TABLES) {
      item->index = m->table_count;
      WASM_ADD(m->tables, m->table_count, wasm_limits(w, 1));
    } else if (item->kind == WASM_MEMORIES) {
      item->index = m->memory_count;
      WASM_ADD(m->memories, m->memory_count, wasm_limits(w, 0));
    } else if (item->kind == WASM_GLOBALS) {
      item->index = m->global_count;
      WASM_ADD(m->globals, m->global_count, wasm_global_type(w));
    } else {
      wasm_unknown_kind(w, item->kind);
    }
    m->imported[item->kind]++;
  }
}

static void wasm_read_exports(WasmReader *w) {
  WasmModule *m = w->module;
  uint32_t count = wasm_count(w, 1000000, "exports");
  m->exports = wasm_room(w, count, sizeof *m->exports);
  for (uint32_t i = 0; i < count; i++) {
    WasmName *item = &m->exports[m->export_count++];
    item->name = wasm_text(w, &item->name_length);
    item->kind = wasm_byte(w);
    if (item->kind > WASM_GLOBALS) {
      wasm_unknown_kind(w, item->kind);
    }
    const uint32_t counts[] = {m->function_count, m->table_count, m->memory_count,
                               m->global_count};
    static const char *const names[] = {"function", "table", "memory", "global"};
    item->index = wasm_place(w, counts[item->kind], names[item->kind]);
    if (item->kind == WASM_FUNCTIONS) {
      m->declared[item->index] = 1;
    }
    for (uint32_t k = 0; k < i; k++) {
      if (m->exports[k].name_length == item->name_length &&
          !memcmp(m->exports[k].name, item->name, item->name_length)) {
        wasm_bad(w, "there are two exports with the name '%.60s'", item->name);
      }
    }
  }
}

static void wasm_read_elements(WasmReader *w) {
  WasmModule *m = w->module;
  uint32_t count = wasm_count(w, 10000000, "element segments");
  m->elements = wasm_room(w, count, sizeof *m->elements);
  for (uint32_t i = 0; i < count; i++) {
    WasmSegment *s = &m->elements[m->element_count++];
    uint32_t flags = wasm_u32(w);
    if (flags > 7) {
      wasm_bad(w, "invalid flags %u of an element segment", flags);
    }
    int active = !(flags & 1);
    s->place = active ? 0 : flags & 2 ? -2 : -1;
    s->expressions = flags >> 2 & 1;
    s->type = WT_FUNC;
    if (active) {
      s->table = flags & 2 ? wasm_u32(w) : 0;
      if (s->table >= m->table_count) {
        wasm_bad(w, "there is no table %u", s->table);
      }
      s->at = wasm_constant(w, WT_I32, m->global_count);
    }
    if (flags & 3) {
      uint8_t kind = wasm_byte(w);
      if (s->expressions) {
        s->type = wasm_reference_type(w, kind);
      } else if (kind) {
        wasm_bad(w, "invalid element kind 0x%x", kind);
      }
    }
    if (active && !wasm_fits(s->type, m->tables[s->table].type)) {
      wasm_bad(w, "the types of a table and its segment differ");
    }
    s->count = wasm_count(w, 10000000, "elements");
    s->from = (size_t)(w->at - m->bytes);
    for (uint32_t k = 0; k < s->count; k++) {
      if (s->expressions) {
        wasm_constant(w, s->type, m->global_count);
      } else {
        m->declared[wasm_function_place(w)] = 1;
      }
    }
    s->to = (size_t)(w->at - m->bytes);
  }
}

static void wasm_read_data(WasmReader *w) {
  WasmModule *m = w->module;
  uint32_t count = wasm_count(w, 100000, "data segments");
  if (m->said_data && count != m->data_said) {
    wasm_bad(w, "the module says it has %u data segments", m->data_said);
  }
  m->data = wasm_room(w, count, sizeof *m->data);
  for (uint32_t i = 0; i < count; i++) {
    WasmSegment *s = &m->data[m->data_count++];
    uint32_t flags = wasm_u32(w);
    if (flags > 2) {
      wasm_bad(w, "invalid flags %u of a data segment", flags);
    }
    s->place = flags == 1 ? -1 : 0;
    if (flags != 1) {
      if ((flags == 2 ? wasm_u32(w) : 0) >= m->memory_count) {
        wasm_bad(w, "there is no memory for a data segment");
      }
      s->at = wasm_constant(w, WT_I32, m->global_count);
    }
    uint32_t size = wasm_u32(w);
    if (size > (size_t)(w->end - w->at)) {
      wasm_bad(w, "a data segment is longer than its section");
    }
    s->from = (size_t)(w->at - m->bytes);
    w->at += size;
    s->to = (size_t)(w->at - m->bytes);
  }
}

static void wasm_read_section(WasmReader *w, uint8_t id) {
  WasmModule *m = w->module;
  uint32_t count;
  switch (id) {
  case 1:
    wasm_read_types(w);
    return;
  case 2:
    wasm_read_imports(w);
    return;
  case 3:
    count = wasm_count(w, 1000000, "functions");
    m->bodies = wasm_room(w, count, sizeof *m->bodies);
    for (uint32_t i = 0; i < count; i++) {
      uint32_t type = wasm_place(w, m->type_count, "type");
      m->bodies[m->body_count++].type = type;
      wasm_add_function(w, type);
    }
    return;
  case 4:
    count = wasm_count(w, 100000, "tables");
    for (uint32_t i = 0; i < count; i++) {
      WasmLimits limits = wasm_limits(w, 1);
      if (limits.type == WT_EXTERN_SET || limits.type == WT_FUNC_SET) {
        wasm_bad(w, "a table has no first value");
      }
      WASM_ADD(m->tables, m->table_count, limits);
    }
    return;
  case 5:
    count = wasm_count(w, 100000, "memories");
    for (uint32_t i = 0; i < count; i++) {
      WASM_ADD(m->memories, m->memory_count, wasm_limits(w, 0));
    }
    return;
  case 6:
    count = wasm_count(w, 1000000, "globals");
    m->global_values = wasm_room(w, m->global_count + (size_t)count, sizeof(size_t));
    for (uint32_t i = 0; i < count; i++) {
      WasmGlobalType type = wasm_global_type(w);
      m->global_values[m->global_count] = wasm_constant(w, type.type, m->global_count);
      WASM_ADD(m->globals, m->global_count, type);
    }
    return;
  case 7:
    wasm_read_exports(w);
    return;
  case 8:
    m->start = wasm_function_place(w);
    m->has_start = 1;
    if (m->types[m->functions[m->start]].parameters ||
        m->types[m->functions[m->start]].results) {
      wasm_bad(w, "the start function takes or gives values");
    }
    return;
  case 9:
    wasm_read_elements(w);
    return;
  case 10:
    count = wasm_u32(w);
    if (count != m->body_count) {
      wasm_bad(w, "there are %u functions and %u bodies", m->body_count, count);
    }
    for (uint32_t i = 0; i < count; i++) {
      uint32_t size = wasm_u32(w);
      if (size > (size_t)(w->end - w->at)) {
        wasm_bad(w, "a function is longer than its section");
      }
      m->bodies[i].from = (size_t)(w->at - m->bytes);
      w->at += size;
      m->bodies[i].to = (size_t)(w->at - m->bytes);
    }
    return;
  case 11:
    wasm_read_data(w);
    return;
  default:
    m->data_said = wasm_u32(w);
    m->said_data = 1;
  }
}

static void wasm_read(WasmReader *w) {
  WasmModule *m = w->module;
  static const uint8_t head[] = {0, 'a', 's', 'm', 1, 0, 0, 0};
  w->at = m->bytes;
  w->end = m->bytes + m->size;
  if (m->size < 4 || memcmp(m->bytes, head, 4)) {
    wasm_bad(w, "expected magic word 00 61 73 6d");
  }
  if (m->size < 8 || memcmp(m->bytes + 4, head + 4, 4)) {
    wasm_bad(w, "expected version 01 00 00 00");
  }
  w->at += 8;
  /* The order of the sections: the number of data segments comes before the code. */
  static const uint8_t order[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 10, 12, 13, 11};
  uint8_t last = 0;
  int code = 0;
  while (w->at < m->bytes + m->size) {
    w->end = m->bytes + m->size;
    uint8_t id = wasm_byte(w);
    uint32_t size = wasm_u32(w);
    if (size > (size_t)(w->end - w->at)) {
      wasm_bad(w, "a section is longer than the module");
    }
    w->end = w->at + size;
    if (!id) {
      WasmSection section = {0};
      section.name = wasm_text(w, &section.name_length);
      section.from = (size_t)(w->at - m->bytes);
      section.to = (size_t)(w->end - m->bytes);
      WASM_ADD(m->sections, m->section_count, section);
      w->at = w->end;
      continue;
    }
    if (id == 13) {
      wasm_bad(w, "exceptions are not supported");
    }
    if (id > 12) {
      wasm_bad(w, "unknown section code 0x%x", id);
    }
    if (order[id] <= last) {
      wasm_bad(w, "unexpected section %u", id);
    }
    last = order[id];
    code |= id == 10;
    if (id > 3 && !m->declared) {
      m->declared = wasm_room(w, m->function_count, 1);
    }
    wasm_read_section(w, id);
    if (w->at != w->end) {
      wasm_bad(w, "a section has %zu more bytes", (size_t)(w->end - w->at));
    }
  }
  if (!code && m->body_count) {
    wasm_bad(w, "the bodies of the functions are missing");
  }
  if (m->said_data && m->data_said != m->data_count) {
    wasm_bad(w, "the module says it has %u data segments", m->data_said);
  }
  if (m->memory_count > 1) {
    wasm_bad(w, "only one memory is supported");
  }
  for (uint32_t i = 0; i < m->body_count; i++) {
    wasm_body(w, &m->bodies[i]);
  }
}

static void wasm_free(void *data) {
  WasmModule *m = data;
  for (uint32_t i = 0; m->types && i < m->type_count; i++) {
    free(m->types[i].types);
  }
  for (uint32_t i = 0; m->imports && i < m->import_count; i++) {
    free(m->imports[i].module);
    free(m->imports[i].name);
  }
  for (uint32_t i = 0; m->exports && i < m->export_count; i++) {
    free(m->exports[i].name);
  }
  for (uint32_t i = 0; m->bodies && i < m->body_count; i++) {
    free(m->bodies[i].code);
  }
  for (uint32_t i = 0; i < m->section_count; i++) {
    free(m->sections[i].name);
  }
  void *const parts[] = {m->bytes,     m->types,         m->imports,  m->exports,
                         m->functions, m->bodies,        m->tables,   m->memories,
                         m->globals,   m->global_values, m->elements, m->data,
                         m->sections,  m->declared};
  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
    free(parts[i]);
  }
  free(m);
}

/* The module in SIZE bytes, or NULL and the reason in MESSAGE. */
static WasmModule *wasm_load(const uint8_t *bytes, size_t size, char message[160]) {
  WasmModule *m = calloc(1, sizeof *m);
  WasmReader *w = calloc(1, sizeof *w);
  uint8_t *copy = malloc(size + 1);
  int fits = m && w && copy;
  if (fits) {
    memcpy(copy, bytes, size);
    m->bytes = copy;
    m->size = size;
    w->module = m;
    if (setjmp(w->failed)) {
      memcpy(message, w->message, sizeof w->message);
      fits = 0;
    } else {
      wasm_read(w);
    }
    free(w->stack);
    free(w->locals);
    free(w->blocks);
    free(w->code);
  } else {
    strcpy(message, "out of memory");
    free(copy);
  }
  free(w);
  if (!fits && m) {
    wasm_free(m);
  }
  return fits ? m : NULL;
}
