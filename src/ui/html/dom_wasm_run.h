/* Runs the code that dom_wasm_code.h leaves. An instance keeps its memory, tables and
 * globals in the states of the page's own objects, see dom_memory.h, so that a program
 * and the module always see the same values. */

/* A reference on the stack is the place of the value in this list, counted from 1. */
typedef struct {
  uint64_t *values;
  size_t room;
  ZxValue instance, references;
  struct WasmFrame *frames;
  size_t depth, frame_room;
} WasmStack;

typedef struct {
  ZxValue module;    /* Keeps the code. */
  ZxValue functions; /* The function that a program sees, or nothing before it asks. */
  ZxValue targets;   /* Of the imported functions: what they call. */
  ZxValue tables, globals, memory;
  ZxValue scratch;         /* A BigInt64Array of one, for numbers of 64 bits. */
  ZxValue errors, exports; /* The error classes, and what a program gets. */
  const WasmModule *code;
  uint8_t *dropped_data, *dropped_elements;
} WasmInstance;

typedef struct WasmFrame {
  WasmInstance *in;
  ZxValue instance;
  const WasmBody *body;
  const uint32_t *at;
  uint64_t *base;
} WasmFrame;

static void wasm_instance_free(void *data) {
  WasmInstance *in = data;
  free(in->dropped_data);
  free(in->dropped_elements);
  free(in);
}

static void wasm_instance_trace(void *data, void (*mark)(ZxValue)) {
  WasmInstance *in = data;
  ZxValue *const parts[] = {&in->module,  &in->functions, &in->targets,
                            &in->tables,  &in->globals,   &in->memory,
                            &in->scratch, &in->errors,    &in->exports};
  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
    mark(*parts[i]);
  }
}

static void wasm_stack_free(void *data) {
  WasmStack *s = data;
  free(s->values);
  free(s->frames);
  free(s);
}

static void wasm_stack_trace(void *data, void (*mark)(ZxValue)) {
  WasmStack *s = data;
  mark(s->instance);
  mark(s->references);
  for (size_t i = 0; i < s->depth; i++) {
    mark(s->frames[i].instance);
  }
}

static const ZxClass wasm_module_class = {"WebAssembly code", wasm_free, NULL, NULL},
                     wasm_instance_class = {"WebAssembly instance", wasm_instance_free,
                                            wasm_instance_trace, NULL},
                     wasm_stack_class = {"WebAssembly stack", wasm_stack_free,
                                         wasm_stack_trace, NULL};

enum { WASM_COMPILE_ERROR, WASM_LINK_ERROR, WASM_RUNTIME_ERROR };

static _Noreturn void wasm_fail(ZxRuntime *r, ZxValue errors, int kind,
                                const char *message) {
  ZxValue text = zx_utf8(r, message);
  zx_throw(r, wasm_error(r, errors.heap->items[kind], &text, 1));
}

static _Noreturn void wasm_trap(ZxRuntime *r, const WasmInstance *in,
                                const char *message) {
  wasm_fail(r, in->errors, WASM_RUNTIME_ERROR, message);
}

/* The bytes of a memory. A view of its buffer stays with its state. */
static uint8_t *wasm_memory_bytes(ZxRuntime *r, ZxValue memory, size_t *size) {
  *size = 0;
  if (memory.type != ZX_ARRAY) {
    return NULL;
  }
  ZxValue *slots = memory.heap->items;
  if (slots[WASM_VIEW].type == ZX_VOID ||
      !zx_same_value(zx_view_storage(slots[WASM_VIEW]), slots[WASM_DATA])) {
    ZxValue params[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_NEW), slots[WASM_DATA]};
    slots[WASM_VIEW] = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), params, 3);
  }
  int kind;
  uint8_t *bytes = (uint8_t *)zx_numeric_elements(slots[WASM_VIEW], &kind, size);
  return bytes;
}

static uint64_t wasm_keep(ZxRuntime *r, WasmStack *s, ZxValue value) {
  if (value.type == ZX_NULL) {
    return 0;
  }
  ZxHeap *list = s->references.heap;
  for (size_t i = list->length, end = i > 8 ? i - 8 : 0; i-- > end;) {
    if (value.type >= ZX_STRING && list->items[i].type == value.type &&
        list->items[i].heap == value.heap) {
      return i + 1;
    }
  }
  zx_array_push(r, s->references, value);
  return s->references.heap->length;
}

static ZxValue wasm_reference_at(const WasmStack *s, uint64_t place) {
  return place ? s->references.heap->items[place - 1] : zx_null();
}

static uint64_t wasm_word(ZxRuntime *r, const WasmInstance *in, WasmStack *s, int type,
                          ZxValue value) {
  if (type == WT_I32) {
    return (uint32_t)(int32_t)value.number;
  }
  if (type == WT_F32) {
    float number = (float)value.number;
    uint32_t bits;
    memcpy(&bits, &number, sizeof bits);
    return bits;
  }
  uint64_t bits = 0;
  if (type == WT_F64) {
    memcpy(&bits, &value.number, sizeof bits);
    return bits;
  }
  if (type == WT_I64) {
    zx_set(r, in->scratch, zx_number(0), value);
    int kind;
    size_t count;
    memcpy(&bits, zx_numeric_elements(in->scratch, &kind, &count), sizeof bits);
    return bits;
  }
  return wasm_keep(r, s, value);
}

static ZxValue wasm_value_at(ZxRuntime *r, const WasmStack *s, int type,
                             uint64_t word) {
  if (type == WT_I32) {
    return zx_number((int32_t)(uint32_t)word);
  }
  if (type == WT_F32) {
    float number;
    uint32_t bits = (uint32_t)word;
    memcpy(&number, &bits, sizeof number);
    return zx_number(number);
  }
  if (type == WT_F64) {
    double number;
    memcpy(&number, &word, sizeof number);
    return zx_number(number);
  }
  return type == WT_I64 ? zx_bigint_i64(r, (int64_t)word) : wasm_reference_at(s, word);
}

/* The types of dom_memory.h for those of a module. */
static int wasm_js_type(int type) {
  return type == WT_I32                               ? WASM_I32
         : type == WT_I64                             ? WASM_I64
         : type == WT_F32                             ? WASM_F32
         : type == WT_F64                             ? WASM_F64
         : type == WT_V128                            ? WASM_V128
         : type == WT_EXTERN || type == WT_EXTERN_SET ? WASM_EXTERNREF
                                                      : WASM_ANYFUNC;
}

static ZxValue wasm_invoke(ZxRuntime *, ZxValue, const ZxValue *, size_t);

/* The instance of a function that a module exports, and its place there; else NULL. */
static WasmInstance *wasm_exported(ZxRuntime *r, ZxValue function, uint32_t *index) {
  if (function.type != ZX_FUNCTION || function.heap->builtin != ZX_HEAP_NATIVE ||
      r->natives[function.heap->function].function != wasm_invoke) {
    return NULL;
  }
  *index = (uint32_t)function.heap->items[1].number;
  return zx_userdata_data(function.heap->items[0], &wasm_instance_class);
}

static const WasmType *wasm_type_of(const WasmInstance *in, uint32_t function) {
  return &in->code->types[in->code->functions[function]];
}

static int wasm_same_type(const WasmType *a, const WasmType *b) {
  return a->parameters == b->parameters && a->results == b->results &&
         !memcmp(a->types, b->types, a->parameters + a->results);
}

static ZxValue wasm_function(ZxRuntime *r, ZxValue instance, uint32_t index) {
  WasmInstance *in = zx_userdata_data(instance, &wasm_instance_class);
  ZxValue *slot = &in->functions.heap->items[index];
  if (slot->type != ZX_VOID) {
    return *slot;
  }
  uint32_t other;
  if (index < in->code->imported[WASM_FUNCTIONS] &&
      wasm_exported(r, in->targets.heap->items[index], &other)) {
    return *slot = in->targets.heap->items[index];
  }
  ZxValue pair[] = {instance, zx_number(index)};
  ZxValue function = *slot = zx_native_closure(r, wasm_invoke, pair, 2);
  char name[16];
  snprintf(name, sizeof name, "%u", index);
  define_hidden(r, function, "name", zx_utf8(r, name), 0);
  define_with(r, function, zx_utf8(r, "length"),
              property_of(r, zx_number(wasm_type_of(in, index)->parameters), 0, 0));
  return function;
}

static double wasm_nearest(double x) {
  double floor_x = floor(x), rest = x - floor_x;
  double result = rest < 0.5              ? floor_x
                  : rest > 0.5            ? floor_x + 1
                  : fmod(floor_x, 2) != 0 ? floor_x + 1
                                          : floor_x;
  return isfinite(x) ? copysign(result, x) : x;
}

static double wasm_least(double a, double b) {
  return a != a || b != b ? (double)NAN : a == b ? (signbit(a) ? a : b) : a < b ? a : b;
}

static double wasm_most(double a, double b) {
  return a != a || b != b ? (double)NAN : a == b ? (signbit(a) ? b : a) : a > b ? a : b;
}

/* X without its fraction as an integer of BITS, or what is nearest to it. Sets WRONG if
 * there is no such integer: 1 for NaN and 2 for one that is too large. */
static uint64_t wasm_integer(double x, int bits, int is_signed, int *wrong) {
  double low = is_signed ? -ldexp(1, bits - 1) : 0,
         high = ldexp(1, is_signed ? bits - 1 : bits), whole = trunc(x);
  *wrong = x != x ? 1 : whole < low || whole >= high ? 2 : 0;
  if (x != x) {
    return 0;
  }
  if (whole < low) {
    return is_signed ? 1ull << (bits - 1) : 0;
  }
  if (whole >= high) {
    return is_signed ? (1ull << (bits - 1)) - 1 : bits == 64 ? ~0ull : 0xffffffffull;
  }
  uint64_t value = is_signed ? (uint64_t)(int64_t)whole : (uint64_t)whole;
  return bits == 32 ? (uint32_t)value : value;
}

static uint64_t wasm_checked(ZxRuntime *r, const WasmInstance *in, double x, int bits,
                             int is_signed) {
  int wrong;
  uint64_t value = wasm_integer(x, bits, is_signed, &wrong);
  if (wrong) {
    wasm_trap(r, in, "float unrepresentable in integer range");
  }
  return value;
}

static uint32_t wasm_leading(uint64_t x, int bits) {
  uint32_t n = 0;
  while (n < (uint32_t)bits && !(x >> (bits - 1 - (int)n) & 1)) {
    n++;
  }
  return n;
}

static uint32_t wasm_trailing(uint64_t x, int bits) {
  uint32_t n = 0;
  while (n < (uint32_t)bits && !(x >> n & 1)) {
    n++;
  }
  return n;
}

static uint32_t wasm_ones(uint64_t x) {
  uint32_t n = 0;
  for (; x; x &= x - 1) {
    n++;
  }
  return n;
}

/* Fills a part of a table from a segment. */
static void wasm_fill_table(ZxRuntime *r, ZxValue instance, uint32_t segment,
                            uint32_t table, uint32_t to, uint32_t from, uint32_t count);

static int64_t wasm_grow_memory(ZxRuntime *r, ZxValue *slots, double more) {
  double old = wasm_pages(r, slots);
  if (more > slots[WASM_LIMIT].number - old) {
    return -1;
  }
  wasm_resize_memory(r, slots, old + more);
  return (int64_t)old;
}

static void wasm_prefixed_run(ZxRuntime *r, WasmStack *s, WasmFrame *f, uint32_t op,
                              const uint32_t *operands, uint64_t **top) {
  WasmInstance *in = f->in;
  uint64_t *sp = *top;
  int wrong;
  if (op < 8) {
    double x;
    if (op == 0 || op == 1 || op == 4 || op == 5) {
      uint32_t bits = (uint32_t)sp[-1];
      float narrow;
      memcpy(&narrow, &bits, sizeof narrow);
      x = narrow;
    } else {
      memcpy(&x, &sp[-1], sizeof x);
    }
    sp[-1] = wasm_integer(x, op < 4 ? 32 : 64, !(op & 1), &wrong);
    return;
  }
  uint32_t a = operands[0], b = operands[1];
  if (op == 9) {
    in->dropped_data[a] = 1;
    return;
  }
  if (op == 13) {
    in->dropped_elements[a] = 1;
    return;
  }
  if (op == 16) {
    *(*top)++ = in->tables.heap->items[a].heap->items[WASM_DATA].heap->length;
    return;
  }
  if (op == 15) {
    ZxValue *slots = in->tables.heap->items[a].heap->items, list = slots[WASM_DATA];
    uint32_t more = (uint32_t)sp[-1];
    size_t old = list.heap->length;
    ZxValue value = wasm_reference_at(s, sp[-2]);
    int fits = more <= slots[WASM_LIMIT].number - (double)old;
    for (uint32_t i = 0; fits && i < more; i++) {
      zx_array_push(r, list, value);
    }
    sp[-2] = fits ? old : 0xffffffffu;
    *top = sp - 1;
    return;
  }
  uint32_t to = (uint32_t)sp[-3], from = (uint32_t)sp[-2], count = (uint32_t)sp[-1];
  *top = sp - 3;
  if (op == 12) {
    wasm_fill_table(r, f->instance, a, b, to, from, count);
    return;
  }
  if (op == 14 || op == 17) {
    ZxHeap *target = in->tables.heap->items[a].heap->items[WASM_DATA].heap;
    ZxHeap *source =
        op == 14 ? in->tables.heap->items[b].heap->items[WASM_DATA].heap : NULL;
    if ((uint64_t)to + count > target->length ||
        (source && (uint64_t)from + count > source->length)) {
      wasm_trap(r, in, "table index is out of bounds");
    }
    if (source) {
      memmove(target->items + to, source->items + from, count * sizeof(ZxValue));
    }
    for (uint32_t i = 0; !source && i < count; i++) {
      target->items[to + i] = wasm_reference_at(s, sp[-2]);
    }
    return;
  }
  size_t size;
  uint8_t *memory = wasm_memory_bytes(r, in->memory, &size);
  const WasmSegment *segment = op == 8 ? &in->code->data[a] : NULL;
  size_t rest = segment && !in->dropped_data[a] ? segment->to - segment->from : 0;
  if ((uint64_t)to + count > size || (op == 10 && (uint64_t)from + count > size) ||
      (segment && (uint64_t)from + count > rest)) {
    wasm_trap(r, in, "memory access out of bounds");
  }
  if (count && op == 11) {
    memset(memory + to, (int)(from & 0xff), count);
  } else if (count) {
    memmove(memory + to,
            segment ? in->code->bytes + segment->from + from : memory + from, count);
  }
}

/* Makes room for a call of FUNCTION, whose arguments are on the stack below SP. */
static uint64_t *wasm_enter(ZxRuntime *r, WasmStack *s, ZxValue instance,
                            uint32_t function, uint64_t *sp) {
  WasmInstance *in = zx_userdata_data(instance, &wasm_instance_class);
  const WasmBody *body = &in->code->bodies[function - in->code->imported[0]];
  uint32_t parameters = wasm_type_of(in, function)->parameters;
  size_t used = (size_t)(sp - s->values),
         wanted = used + body->locals + body->highest + 4;
  if (s->depth >= 20000 || wanted > 4000000) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "Maximum call stack size exceeded");
  }
  if (wanted > s->room) {
    size_t room = wanted * 2;
    uint64_t *before = s->values, *grown = malloc(room * sizeof *grown);
    if (!grown) {
      zx_error("out of memory");
    }
    memcpy(grown, before, used * sizeof *grown);
    for (size_t i = 0; i < s->depth; i++) {
      s->frames[i].base = grown + (s->frames[i].base - before);
    }
    free(before);
    s->values = grown;
    s->room = room;
    sp = grown + used;
  }
  if (s->depth == s->frame_room) {
    size_t room = s->frame_room ? s->frame_room * 2 : 8;
    WasmFrame *grown = realloc(s->frames, room * sizeof *grown);
    if (!grown) {
      zx_error("out of memory");
    }
    s->frames = grown;
    s->frame_room = room;
  }
  s->frames[s->depth++] = (WasmFrame){.in = in,
                                      .instance = instance,
                                      .body = body,
                                      .at = body->code + 1,
                                      .base = sp - parameters};
  memset(sp, 0, body->locals * sizeof *sp);
  return sp + body->locals;
}

/* Calls an imported function of the program with the arguments below SP. */
static uint64_t *wasm_call_out(ZxRuntime *r, WasmStack *s, WasmInstance *in,
                               uint32_t function, uint64_t *sp) {
  const WasmType *type = wasm_type_of(in, function);
  size_t used = (size_t)(sp - s->values);
  ZxValue live[] = {zx_array(r, NULL, type->parameters), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  for (uint32_t i = 0; i < type->parameters; i++) {
    live[0].heap->items[i] = zx_void();
  }
  r->roots = &roots;
  for (uint32_t i = 0; i < type->parameters; i++) {
    if (type->types[i] == WT_V128) {
      zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR,
                     "type incompatibility when transforming from/to JS");
    }
    live[0].heap->items[i] =
        wasm_value_at(r, s, type->types[i], sp[(ptrdiff_t)i - type->parameters]);
  }
  live[1] = zx_call(r, in->targets.heap->items[function], live[0].heap->items,
                    type->parameters);
  sp = s->values + used - type->parameters;
  const uint8_t *results = type->types + type->parameters;
  if (type->results == 1) {
    ZxValue value = live[1] = wasm_value(r, wasm_js_type(results[0]), live[1], 0);
    sp[0] = wasm_word(r, in, s, results[0], value);
  } else if (type->results) {
    ZxValue from = zx_get(r, zx_builtin(r, ZX_BUILTIN_ARRAY), zx_utf8(r, "from"));
    live[1] = zx_call(r, from, &live[1], 1);
    if (live[1].heap->length != type->results) {
      zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "multi-return length mismatch");
    }
    if (used + type->results > s->room) {
      zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "Maximum call stack size exceeded");
    }
    for (uint32_t i = 0; i < type->results; i++) {
      ZxValue *item = &live[1].heap->items[i];
      *item = wasm_value(r, wasm_js_type(results[i]), *item, 0);
      sp[i] = wasm_word(r, in, s, results[i], *item);
    }
  }
  r->roots = roots.parent;
  return sp + type->results;
}

/* Numbers of all kinds in the words of the stack. */
static float wasm_f32(uint64_t word) {
  uint32_t bits = (uint32_t)word;
  float x;
  memcpy(&x, &bits, sizeof x);
  return x;
}

static double wasm_f64(uint64_t word) {
  double x;
  memcpy(&x, &word, sizeof x);
  return x;
}

static uint64_t wasm_from_f32(float x) {
  uint32_t bits;
  memcpy(&bits, &x, sizeof bits);
  return bits;
}

static uint64_t wasm_from_f64(double x) {
  uint64_t bits;
  memcpy(&bits, &x, sizeof bits);
  return bits;
}

/* The operations on numbers, of which A is the first and B, if any, the second. */
static uint64_t wasm_number(ZxRuntime *r, const WasmInstance *in, uint32_t op,
                            uint64_t a, uint64_t b) {
  uint32_t x = (uint32_t)a, y = (uint32_t)b;
  int32_t sx = (int32_t)x, sy = (int32_t)y;
  int64_t la = (int64_t)a, lb = (int64_t)b;
  float f = wasm_f32(a), g = wasm_f32(b);
  double d = wasm_f64(a), e = wasm_f64(b);
  if ((op >= 0x6d && op <= 0x70 && !y) || (op >= 0x7f && op <= 0x82 && !b)) {
    wasm_trap(r, in,
              op == 0x6d || op == 0x6e || op == 0x7f || op == 0x80
                  ? "divide by zero"
                  : "remainder by zero");
  }
  if ((op == 0x6d && sx == INT32_MIN && sy == -1) ||
      (op == 0x7f && la == INT64_MIN && lb == -1)) {
    wasm_trap(r, in, "divide result unrepresentable");
  }
  switch (op) {
  case 0x45:
    return !x;
  case 0x46:
    return x == y;
  case 0x47:
    return x != y;
  case 0x48:
    return sx < sy;
  case 0x49:
    return x < y;
  case 0x4a:
    return sx > sy;
  case 0x4b:
    return x > y;
  case 0x4c:
    return sx <= sy;
  case 0x4d:
    return x <= y;
  case 0x4e:
    return sx >= sy;
  case 0x4f:
    return x >= y;
  case 0x50:
    return !a;
  case 0x51:
    return a == b;
  case 0x52:
    return a != b;
  case 0x53:
    return la < lb;
  case 0x54:
    return a < b;
  case 0x55:
    return la > lb;
  case 0x56:
    return a > b;
  case 0x57:
    return la <= lb;
  case 0x58:
    return a <= b;
  case 0x59:
    return la >= lb;
  case 0x5a:
    return a >= b;
  case 0x5b:
    return f == g;
  case 0x5c:
    return f != g;
  case 0x5d:
    return f < g;
  case 0x5e:
    return f > g;
  case 0x5f:
    return f <= g;
  case 0x60:
    return f >= g;
  case 0x61:
    return d == e;
  case 0x62:
    return d != e;
  case 0x63:
    return d < e;
  case 0x64:
    return d > e;
  case 0x65:
    return d <= e;
  case 0x66:
    return d >= e;
  case 0x67:
    return wasm_leading(x, 32);
  case 0x68:
    return wasm_trailing(x, 32);
  case 0x69:
    return wasm_ones(x);
  case 0x6a:
    return x + y;
  case 0x6b:
    return x - y;
  case 0x6c:
    return x * y;
  case 0x6d:
    return (uint32_t)(sx / sy);
  case 0x6e:
    return x / y;
  case 0x6f:
    return sy == -1 ? 0 : (uint32_t)(sx % sy);
  case 0x70:
    return x % y;
  case 0x71:
    return x & y;
  case 0x72:
    return x | y;
  case 0x73:
    return x ^ y;
  case 0x74:
    return x << (y & 31);
  case 0x75:
    return (uint32_t)(sx >> (y & 31));
  case 0x76:
    return x >> (y & 31);
  case 0x77:
    return (uint32_t)(x << (y & 31) | x >> (-y & 31));
  case 0x78:
    return (uint32_t)(x >> (y & 31) | x << (-y & 31));
  case 0x79:
    return wasm_leading(a, 64);
  case 0x7a:
    return wasm_trailing(a, 64);
  case 0x7b:
    return wasm_ones(a);
  case 0x7c:
    return a + b;
  case 0x7d:
    return a - b;
  case 0x7e:
    return a * b;
  case 0x7f:
    return (uint64_t)(la / lb);
  case 0x80:
    return a / b;
  case 0x81:
    return lb == -1 ? 0 : (uint64_t)(la % lb);
  case 0x82:
    return a % b;
  case 0x83:
    return a & b;
  case 0x84:
    return a | b;
  case 0x85:
    return a ^ b;
  case 0x86:
    return a << (b & 63);
  case 0x87:
    return (uint64_t)(la >> (b & 63));
  case 0x88:
    return a >> (b & 63);
  case 0x89:
    return a << (b & 63) | a >> (-b & 63);
  case 0x8a:
    return a >> (b & 63) | a << (-b & 63);
  case 0x8b:
    return x & 0x7fffffffu;
  case 0x8c:
    return x ^ 0x80000000u;
  case 0x8d:
    return wasm_from_f32(ceilf(f));
  case 0x8e:
    return wasm_from_f32(floorf(f));
  case 0x8f:
    return wasm_from_f32(truncf(f));
  case 0x90:
    return wasm_from_f32((float)wasm_nearest(f));
  case 0x91:
    return wasm_from_f32(sqrtf(f));
  case 0x92:
    return wasm_from_f32(f + g);
  case 0x93:
    return wasm_from_f32(f - g);
  case 0x94:
    return wasm_from_f32(f * g);
  case 0x95:
    return wasm_from_f32(f / g);
  case 0x96:
    return wasm_from_f32((float)wasm_least(f, g));
  case 0x97:
    return wasm_from_f32((float)wasm_most(f, g));
  case 0x98:
    return (x & 0x7fffffffu) | (y & 0x80000000u);
  case 0x99:
    return a & ~(1ull << 63);
  case 0x9a:
    return a ^ 1ull << 63;
  case 0x9b:
    return wasm_from_f64(ceil(d));
  case 0x9c:
    return wasm_from_f64(floor(d));
  case 0x9d:
    return wasm_from_f64(trunc(d));
  case 0x9e:
    return wasm_from_f64(wasm_nearest(d));
  case 0x9f:
    return wasm_from_f64(sqrt(d));
  case 0xa0:
    return wasm_from_f64(d + e);
  case 0xa1:
    return wasm_from_f64(d - e);
  case 0xa2:
    return wasm_from_f64(d * e);
  case 0xa3:
    return wasm_from_f64(d / e);
  case 0xa4:
    return wasm_from_f64(wasm_least(d, e));
  case 0xa5:
    return wasm_from_f64(wasm_most(d, e));
  case 0xa6:
    return (a & ~(1ull << 63)) | (b & 1ull << 63);
  case 0xa7:
    return x;
  case 0xa8:
  case 0xa9:
    return wasm_checked(r, in, f, 32, op == 0xa8);
  case 0xaa:
  case 0xab:
    return wasm_checked(r, in, d, 32, op == 0xaa);
  case 0xac:
    return (uint64_t)(int64_t)sx;
  case 0xad:
    return x;
  case 0xae:
  case 0xaf:
    return wasm_checked(r, in, f, 64, op == 0xae);
  case 0xb0:
  case 0xb1:
    return wasm_checked(r, in, d, 64, op == 0xb0);
  case 0xb2:
    return wasm_from_f32((float)sx);
  case 0xb3:
    return wasm_from_f32((float)x);
  case 0xb4:
    return wasm_from_f32((float)la);
  case 0xb5:
    return wasm_from_f32((float)a);
  case 0xb6:
    return wasm_from_f32((float)d);
  case 0xb7:
    return wasm_from_f64(sx);
  case 0xb8:
    return wasm_from_f64(x);
  case 0xb9:
    return wasm_from_f64((double)la);
  case 0xba:
    return wasm_from_f64((double)a);
  case 0xbb:
    return wasm_from_f64(f);
  case 0xc0:
    return (uint32_t)(int32_t)(int8_t)x;
  case 0xc1:
    return (uint32_t)(int32_t)(int16_t)x;
  case 0xc2:
    return (uint64_t)(int64_t)(int8_t)a;
  case 0xc3:
    return (uint64_t)(int64_t)(int16_t)a;
  case 0xc4:
    return (uint64_t)(int64_t)(int32_t)a;
  default:
    return a; /* The bits stay when only the type changes. */
  }
}

/* How many operands the operations from 0x45 take. */
static int wasm_pair(uint32_t op) {
  static const uint8_t single[][2] = {{0x45, 0x45}, {0x50, 0x50}, {0x67, 0x69},
                                      {0x79, 0x7b}, {0x8b, 0x91}, {0x99, 0x9f},
                                      {0xa7, 0xc4}};
  for (size_t i = 0; i < sizeof single / sizeof *single; i++) {
    if (op >= single[i][0] && op <= single[i][1]) {
      return 0;
    }
  }
  return 1;
}

static uint64_t wasm_read_memory(uint32_t op, const uint8_t *at) {
  uint8_t byte;
  uint16_t half;
  uint32_t word;
  uint64_t both;
  memcpy(&byte, at, 1);
  switch (op) {
  case 0x2c:
    return (uint32_t)(int32_t)(int8_t)byte;
  case 0x30:
    return (uint64_t)(int64_t)(int8_t)byte;
  case 0x2d:
  case 0x31:
    return byte;
  default:
    break;
  }
  memcpy(&half, at, 2);
  switch (op) {
  case 0x2e:
    return (uint32_t)(int32_t)(int16_t)half;
  case 0x32:
    return (uint64_t)(int64_t)(int16_t)half;
  case 0x2f:
  case 0x33:
    return half;
  default:
    break;
  }
  memcpy(&word, at, 4);
  if (op == 0x28 || op == 0x2a || op == 0x35) {
    return word;
  }
  if (op == 0x34) {
    return (uint64_t)(int64_t)(int32_t)word;
  }
  memcpy(&both, at, 8);
  return both;
}

static uint32_t wasm_frame_locals(const WasmFrame *f) {
  return f->in->code->types[f->body->type].parameters + f->body->locals;
}

/* Runs the function on top of the stack until it returns, and gives the end of its
 * results. */
static uint64_t *wasm_run(ZxRuntime *r, WasmStack *s, uint64_t *sp) {
  static const uint8_t sizes[] = {4, 8, 4, 8, 1, 1, 2, 2, 1, 1, 2, 2,
                                  4, 4, 4, 8, 4, 8, 1, 2, 1, 2, 4};
  static uint8_t pairs[256];
  if (!pairs[0x46]) {
    for (uint32_t i = 0x45; i <= 0xc4; i++) {
      pairs[i] = (uint8_t)wasm_pair(i);
    }
  }
  size_t size, first_depth = s->depth;
  WasmFrame *f = &s->frames[s->depth - 1];
  uint8_t *memory = wasm_memory_bytes(r, f->in->memory, &size);
  const uint32_t *at = f->at;
  uint64_t *locals = f->base, *floor_at = locals + wasm_frame_locals(f);
  for (;;) {
    uint32_t op = *at++;
    if (op >= 0x45 && op <= 0xc4) {
      /* The most usual ones, and then all the others. */
      if (op == 0x6a) {
        sp--;
        sp[-1] = (uint32_t)(sp[-1] + sp[0]);
      } else if (pairs[op]) {
        sp--;
        sp[-1] = wasm_number(r, f->in, op, sp[-1], sp[0]);
      } else {
        sp[-1] = wasm_number(r, f->in, op, sp[-1], 0);
      }
      continue;
    }
    if (op >= 0x28 && op <= 0x3e) {
      int store = op >= 0x36;
      uint64_t place = (uint64_t)(uint32_t)sp[store ? -2 : -1] + *at++;
      if (place + sizes[op - 0x28] > size) {
        wasm_trap(r, f->in, "memory access out of bounds");
      }
      if (store) {
        memcpy(memory + place, &sp[-1], sizes[op - 0x28]);
        sp -= 2;
      } else {
        sp[-1] = wasm_read_memory(op, memory + place);
      }
      continue;
    }
    switch (op) {
    case 0x00:
      wasm_trap(r, f->in, "unreachable");
    case WI_JUMP:
      at = f->body->code + *at;
      continue;
    case WI_JUMP_IF_NOT:
      at = (uint32_t)*--sp ? at + 1 : f->body->code + *at;
      continue;
    case WI_BRANCH_IF:
      if (!(uint32_t)*--sp) {
        at += 3;
        continue;
      }
      break;
    case WI_BRANCH_TABLE: {
      uint32_t index = (uint32_t)*--sp, count = *at++;
      at += 3 * (size_t)(index < count ? index : count);
      break;
    }
    case WI_BRANCH:
      break;
    case WI_RETURN: {
      uint32_t count = *at;
      memmove(locals, sp - count, count * sizeof *sp);
      sp = locals + count;
      s->depth--;
      if (s->depth < first_depth) {
        return sp;
      }
      f = &s->frames[s->depth - 1];
      at = f->at;
      locals = f->base;
      floor_at = locals + wasm_frame_locals(f);
      memory = wasm_memory_bytes(r, f->in->memory, &size);
      continue;
    }
    case 0x10:
    case 0x11:
    case 0x12:
    case 0x13: {
      WasmInstance *in = f->in, *owner;
      uint32_t index = *at++, target;
      ZxValue function = zx_void(), instance = f->instance;
      if (op & 1) {
        ZxHeap *table = in->tables.heap->items[*at++].heap->items[WASM_DATA].heap;
        uint32_t place = (uint32_t)*--sp;
        if (place >= table->length) {
          wasm_trap(r, in, "table index is out of bounds");
        }
        function = table->items[place];
        owner = wasm_exported(r, function, &target);
        if (!owner ||
            !wasm_same_type(wasm_type_of(owner, target), &in->code->types[index])) {
          wasm_trap(r, in, owner ? "function signature mismatch" : "null function");
        }
        instance = function.heap->items[0];
      } else {
        owner = in;
        target = index;
      }
      while (target < owner->code->imported[WASM_FUNCTIONS]) {
        uint32_t next;
        ZxValue import = owner->targets.heap->items[target];
        WasmInstance *further = wasm_exported(r, import, &next);
        if (!further) {
          break;
        }
        owner = further;
        target = next;
        instance = import.heap->items[0];
      }
      f->at = at;
      int outside = target < owner->code->imported[WASM_FUNCTIONS];
      if (op >= 0x12) { /* The function gives its place to the one that it calls. */
        uint32_t count = wasm_type_of(owner, target)->parameters;
        memmove(locals, sp - count, count * sizeof *sp);
        sp = locals + count;
        if (!outside) {
          s->depth--;
        }
      }
      if (outside) {
        if (s->room < (size_t)(sp - s->values) + wasm_type_of(owner, target)->results) {
          zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "Maximum call stack size exceeded");
        }
        sp = wasm_call_out(r, s, owner, target, sp);
        if (op >= 0x12) {
          s->depth--;
          if (s->depth < first_depth) {
            return sp;
          }
        }
      } else {
        sp = wasm_enter(r, s, instance, target, sp);
      }
      f = &s->frames[s->depth - 1];
      at = f->at;
      locals = f->base;
      floor_at = locals + wasm_frame_locals(f);
      memory = wasm_memory_bytes(r, f->in->memory, &size);
      continue;
    }
    case 0x1a:
      sp--;
      continue;
    case 0x1b:
      sp -= 2;
      sp[-1] = (uint32_t)sp[1] ? sp[-1] : sp[0];
      continue;
    case 0x20:
      *sp++ = locals[*at++];
      continue;
    case 0x21:
      locals[*at++] = *--sp;
      continue;
    case 0x22:
      locals[*at++] = sp[-1];
      continue;
    case 0x23: {
      const WasmGlobalType *type = &f->in->code->globals[*at];
      ZxValue *slots = f->in->globals.heap->items[*at++].heap->items;
      *sp++ = wasm_word(r, f->in, s, type->type, slots[WASM_DATA]);
      continue;
    }
    case 0x24: {
      const WasmGlobalType *type = &f->in->code->globals[*at];
      ZxValue *slots = f->in->globals.heap->items[*at++].heap->items;
      slots[WASM_DATA] = wasm_value_at(r, s, type->type, *--sp);
      continue;
    }
    case 0x25:
    case 0x26: {
      ZxHeap *table = f->in->tables.heap->items[*at++].heap->items[WASM_DATA].heap;
      uint32_t place = (uint32_t)sp[op == 0x25 ? -1 : -2];
      if (place >= table->length) {
        wasm_trap(r, f->in, "table index is out of bounds");
      }
      if (op == 0x25) {
        sp[-1] = wasm_keep(r, s, table->items[place]);
      } else {
        table->items[place] = wasm_reference_at(s, sp[-1]);
        sp -= 2;
      }
      continue;
    }
    case 0x3f:
      *sp++ = size / WASM_PAGE_BYTES;
      continue;
    case 0x40:
      sp[-1] = (uint32_t)wasm_grow_memory(r, f->in->memory.heap->items,
                                          (double)(uint32_t)sp[-1]);
      memory = wasm_memory_bytes(r, f->in->memory, &size);
      continue;
    case 0x41:
      *sp++ = *at++;
      continue;
    case 0x42:
      *sp++ = at[0] | (uint64_t)at[1] << 32;
      at += 2;
      continue;
    case 0xd0:
      *sp++ = 0;
      continue;
    case 0xd1:
      sp[-1] = !sp[-1];
      continue;
    case 0xd2:
      *sp++ = wasm_keep(r, s, wasm_function(r, f->instance, *at++));
      continue;
    default:
      wasm_prefixed_run(r, s, f, op - WI_PREFIXED, at, &sp);
      at += op - WI_PREFIXED < 8 ? 0 : 2;
      continue;
    }
    /* A branch: AT is where it goes, what it takes along and how high the stack is. */
    uint32_t count = at[1];
    uint64_t *to = floor_at + at[2];
    if (sp - count != to) {
      memmove(to, sp - count, count * sizeof *sp);
      sp = to + count;
    }
    at = f->body->code + at[0];
  }
}
