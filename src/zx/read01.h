/* Included by load.c. Decode to the common execution IR only after checking
 * each typed operation. No wire bytes are reinterpreted as host structs. */
#include "ops01.h"
#include "sha256.h"

typedef struct {
  uint32_t arity, result, pack;
  int async;
  const unsigned char *types;
} Signature01;

typedef struct {
  uint32_t type, slot, block, known, saved;
  int capture, undefined;
} Value01;

typedef struct {
  uint32_t start, edges[2], count;
  int seen, signature;
  uint32_t params, *types;
  uint32_t scratch, high, clear;
} Block01;

typedef struct {
  uint32_t op, name;
  int android;
} Binding01;

typedef struct {
  uint32_t len;
  size_t offset;
} Blob01;

/* What a resident image keeps for lazy per-function decoding: the wire
   signature table, the retained import bindings and byte blobs, and where
   the two string pools split. Owned by the program, freed at disposal. */
typedef struct ZxImageReader {
  const unsigned char *image;
  size_t size;
  Signature01 *sig;
  Binding01 *imports;
  Blob01 *blobs;
  uint32_t sig_count, import_count, blob_count, text;
} ZxImageReader;

static int equal01(ZxValue text, const char *ascii) {
  if (text.heap->length != strlen(ascii)) {
    return 0;
  }
  for (size_t i = 0; ascii[i]; i++) {
    if (text.heap->text[i] != (unsigned char)ascii[i]) {
      return 0;
    }
  }
  return 1;
}

static unsigned char parameter01(uint32_t type) {
  switch (type) {
  case ZX01_DYN:
    return 255;
  case ZX01_BOOL:
    return ZX_BOOLEAN;
  case ZX01_TEXT:
    return ZX_STRING;
  case ZX01_FN:
    return ZX_FUNCTION;
  case ZX01_I32:
  case ZX01_F32:
  case ZX01_F64:
    return ZX_NUMBER;
  case ZX01_I64:
    /* Checked by TYPED_ARGUMENT against its internal word tag. */
    return 255;
  case ZX01_ARRAY:
    return ZX_ARRAY;
  case ZX01_OBJECT:
    return ZX_OBJECT;
  case ZX01_NULL_VALUE:
    return ZX_NULL;
  default:
    zx_error("ZX01 unsupported parameter type %u", type);
  }
  return 255;
}

/* Reuse scratch space across functions. Decoding can expand a branch into
   several parallel moves, so its final instruction count is not known until
   both the control flow and the live shared definitions have been checked. */
typedef struct {
  uint32_t *words;
  size_t capacity;
} Words01;

typedef struct {
  Words01 *operands;
  size_t used;
  Reader *in;
  ZxRuntime *runtime;
  Binding01 *imports;
  uint32_t import_count;
  Blob01 *blobs;
  ZxProgram *program;
  ZxFunction *fn;
  Signature01 signature;
  Value01 *values;
  uint32_t count, capacity, block, blocks, text, reg, code_capacity;
  uint32_t base, declared;
  size_t body_start;
  int initializer, environment, shared;
  /* Set once a value or effect falls outside bool, integer and float. */
  int nonscalar;
  /* Result type of each emitted instruction, and the first instruction
     emitted for the operation being decoded. */
  unsigned char *result_types;
  uint32_t op_start;
  struct Dom01 *dom;
  Block01 *cfg;
} Decode01;

static uint32_t vector01(Reader *in, uint32_t width) {
  uint32_t n = word(in);
  if (n > (in->length - in->at) / width) {
    zx_error("ZX01 truncated vector at byte %zu", in->at - 4);
  }
  return n;
}

/* Set while decoding an image whose digest a caller verified against a
   recorded value (checked once at install or by the launch digest store).
   The byte reads still run, so the decoder cannot desync; only the error
   branches are skipped. */
static int trusted01;

static void require01(Reader *in, int ok, const char *message) {
  if (!ok && !trusted01) {
    zx_error("ZX01 %s at byte %zu", message, in->at);
  }
}

/* Both the forward-declaration pass and the decoder must skip exactly the
   same number of words, even for an instruction spanning a large scope. */
static uint32_t instruction_header(Reader *in, uint32_t *op, uint32_t *type) {
  uint32_t header = word(in), n = header >> 16;
  *op = header & 255;
  *type = (header >> 8) & 255;
  if (n == UINT16_MAX) {
    n = word(in);
    require01(in, n >= UINT16_MAX, "noncanonical instruction length");
  }
  require01(in, n <= (in->length - in->at) / 4, "truncated instruction");
  return n;
}

static uint32_t index01(Reader *in, uint32_t limit) {
  uint32_t i = word(in);
  require01(in, i < limit, "invalid table index");
  return i;
}

/* Walks one wire body without decoding it, leaving the reader at the next
   function record. Its structure is validated when the body is decoded on
   first call. */
static void skip_body01(Reader *in) {
  uint32_t blocks = vector01(in, 12);
  for (uint32_t b = 0; b < blocks; b++) {
    uint32_t params = vector01(in, 4);
    in->at += (size_t)params * 4;
    uint32_t ops = vector01(in, 4);
    for (uint32_t i = 0; i < ops; i++) {
      uint32_t op, type, n = instruction_header(in, &op, &type);
      in->at += (size_t)n * 4;
    }
  }
}

static void *grow01(void *old, uint32_t *capacity, size_t width) {
  if (*capacity >= UINT32_MAX / 2 || *capacity > SIZE_MAX / width / 2) {
    zx_error("ZX01 graph limit exceeded");
  }
  *capacity = *capacity ? *capacity * 2 : 16;
  void *p = realloc(old, *capacity * width);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static uint32_t *emit01(Decode01 *d, uint32_t op, uint32_t n) {
  ZxFunction *f = d->fn;
  if (f->length == d->code_capacity) {
    f->code = grow01(f->code, &d->code_capacity, sizeof *f->code);
    d->result_types = realloc(d->result_types, d->code_capacity);
    if (!d->result_types) {
      zx_error("out of memory");
    }
  }
  d->result_types[f->length] = 0;
  Words01 *pool = d->operands;
  size_t limit = SIZE_MAX / sizeof(uint32_t);
  require01(d->in, n <= limit - d->used, "operand limit");
  size_t end = d->used + n;
  if (end > pool->capacity) {
    size_t size = end <= limit / 2 ? end * 2 : end;
    uint32_t *words = realloc(pool->words, size * sizeof *words);
    if (!words) {
      zx_error("out of memory");
    }
    pool->capacity = size;
    pool->words = words;
  }
  f->code[f->length++] = (ZxInstruction){op, n, NULL};
  d->used = end;
  /* The result is valid only until the next emit. */
  return pool->words + (end - n);
}

/* Only graphs with direct references across non-entry blocks need the
   dominator tree. Predecessor lists and the DFS stack are temporary. */
typedef struct Dom01 {
  uint32_t rank, parent, first, next, begin, end;
} Dom01;

typedef struct {
  uint32_t from, next;
} Pred01;

static Dom01 *dominators01(Decode01 *d, uint32_t *stack) {
  uint32_t n = d->blocks, size = 1, left = n;
  Dom01 *dom = alloc(n, sizeof *dom);
  uint32_t *order = alloc(n, sizeof *order);
  Pred01 *edges = alloc(n, 2 * sizeof *edges);
  stack[0] = 0;
  dom[0].parent = UINT32_MAX;
  while (size) {
    uint32_t id = stack[size - 1];
    Block01 *b = &d->cfg[id];
    if (dom[id].next == b->count) {
      dom[id].rank = --left;
      order[left] = id;
      size--;
      continue;
    }
    uint32_t i = dom[id].next++, child = b->edges[i], edge = id * 2 + i;
    edges[edge] = (Pred01){id, dom[child].first};
    dom[child].first = edge + 1;
    if (!dom[child].parent) {
      dom[child].parent = UINT32_MAX;
      stack[size++] = child;
    }
  }
  /* In reverse postorder at least one incoming edge is already known.
     Intersect the predecessor chains until backedges stop changing them. */
  dom[0].parent = 0;
  int changed;
  do {
    changed = 0;
    for (uint32_t i = 1; i < n; i++) {
      Dom01 *b = dom + order[i];
      uint32_t idom = UINT32_MAX;
      for (uint32_t k = b->first; k; k = edges[k - 1].next) {
        uint32_t j = edges[k - 1].from;
        if (dom[j].parent == UINT32_MAX) {
          continue;
        }
        if (idom == UINT32_MAX) {
          idom = j;
        }
        while (j != idom) {
          if (dom[j].rank > dom[idom].rank) {
            j = dom[j].parent;
          } else {
            idom = dom[idom].parent;
          }
        }
      }
      if (b->parent != idom) {
        b->parent = idom;
        changed = 1;
      }
    }
  } while (changed);
  free(order);
  free(edges);
  /* Number subtrees for constant-time dominance checks, without recursion. */
  for (uint32_t i = 0; i < n; ++i) {
    dom[i].first = 0;
  }
  for (uint32_t i = 1; i < n; ++i) {
    Dom01 *parent = dom + dom[i].parent;
    dom[i].next = parent->first;
    parent->first = i;
  }
  uint32_t stamp = 1;
  stack[size++] = 0;
  while (size) {
    Dom01 *b = dom + stack[size - 1];
    if (b->first) {
      uint32_t child = b->first;
      b->first = dom[child].next;
      dom[child].begin = stamp++;
      stack[size++] = child;
    } else {
      b->end = stamp;
      size--;
    }
  }
  return dom;
}

static void move01(Decode01 *d, uint32_t to, uint32_t from, uint32_t type);

static void define01(Decode01 *d, Value01 v) {
  if (d->count == d->capacity) {
    d->values = grow01(d->values, &d->capacity, sizeof *d->values);
  }
  if (d->fn->length > d->op_start) {
    d->result_types[d->fn->length - 1] = (unsigned char)v.type;
  }
  if (d->count < d->declared) {
    v.saved = d->values[d->count].saved;
    if (d->dom && v.saved) {
      move01(d, v.saved - 1, v.slot, v.type);
    }
  }
  v.block = d->block;
  d->values[d->count++] = v;
  /* An encoder's undefined constant is unused or only a void return. */
  d->nonscalar |= !zx01_scalar(v.type) && !v.undefined;
}

/* A dominating block may be serialized after its use. Index declarations
   lazily, leaving full instruction validation to the regular decoder. */
static void declarations01(Decode01 *d) {
  Reader in = *d->in;
  in.at = d->body_start;
  uint32_t id = 0;
  for (uint32_t b = 0; b < d->blocks; ++b) {
    uint32_t params = vector01(&in, 4);
    for (uint32_t i = 0; i < params; ++i, ++id) {
      uint32_t type = word(&in);
      if (id < d->count) {
        continue;
      }
      if (id == d->capacity) {
        d->values = grow01(d->values, &d->capacity, sizeof *d->values);
      }
      d->values[id] = (Value01){.type = type, .block = b};
    }
    uint32_t ops = vector01(&in, 4);
    for (uint32_t i = 0; i < ops; ++i) {
      uint32_t op, type, n = instruction_header(&in, &op, &type);
      if (type && id++ >= d->count) {
        if (id - 1 == d->capacity) {
          d->values = grow01(d->values, &d->capacity, sizeof *d->values);
        }
        Value01 *v = d->values + id - 1;
        *v = (Value01){.type = type, .block = b};
        if (op == ZX01_BOX && n == 1) {
          v->known = UINT32_MAX;
          v->slot = zx_image_word(in.data + in.at);
        } else if (op == ZX01_INTRINSIC && n) {
          uint32_t operation = zx_image_word(in.data + in.at);
          uint32_t selector = n > 1 ? zx_image_word(in.data + in.at + 4) : 0;
          v->known = zx01_intrinsic_type(operation, selector);
        }
      }
      in.at += (size_t)n * 4;
    }
  }
  for (uint32_t i = d->count; i < id; ++i) {
    Value01 *v = d->values + i;
    if (v->known == UINT32_MAX) {
      require01(d->in, v->slot < id, "undefined box input");
      v->known = d->values[v->slot].type;
      v->slot = 0;
    }
  }
  d->declared = id;
}

static uint32_t value_type01(Decode01 *d, uint32_t i, const char *message) {
  if (i >= d->count) {
    if (!d->declared) {
      declarations01(d);
    }
    require01(d->in, i < d->declared && d->values[i].block > d->block, message);
  }
  return d->values[i].type;
}

static Value01 input01(Decode01 *d, uint32_t i, uint32_t type) {
  value_type01(d, i, "undefined SSA input");
  Value01 v = d->values[i];
  require01(d->in, v.slot != UINT32_MAX, "argument pack requires projection");
  if (v.block && v.block != d->block) {
    if (!d->dom) {
      d->shared = 1;
      if (v.type != ZX01_CELL) {
        d->values[i].saved = 1;
      }
    } else {
      Dom01 from = d->dom[v.block], to = d->dom[d->block];
      require01(d->in, from.begin <= to.begin && to.begin < from.end,
                "non-dominating SSA input");
      if (v.saved) {
        v.slot = v.saved - 1;
      }
    }
  }
  require01(d->in, v.type == type, "wrong operand type");
  return v;
}

static uint32_t reg01(Decode01 *d) {
  uint32_t n = d->reg++;
  if (d->reg > d->fn->registers) {
    d->fn->registers = d->reg;
  }
  return n;
}

/* i64 and f32 values, conversions other than i32 and f64 Number forms, and
   bit casts use the typed register operations. i32 and f64 keep the forms
   shared with existing i32 and Number operations. */
static int typed01(Decode01 *d, uint32_t op, uint32_t type, const uint32_t *a,
                   uint32_t n, Value01 *v) {
  Reader *in = d->in;
  uint32_t *out;
  if (op == ZX01_COMPARE) {
    if (n != 3) {
      return 0;
    }
    uint32_t operand = value_type01(d, a[1], "undefined comparison input");
    if (operand != ZX01_I64 && operand != ZX01_F32) {
      return 0;
    }
    require01(
        in,
        type == ZX01_BOOL &&
            (operand == ZX01_I64 ? a[0] < 10 : a[0] < 2 || (a[0] >= 10 && a[0] <= 13)),
        "invalid comparison predicate");
    uint32_t x = input01(d, a[1], operand).slot, y = input01(d, a[2], operand).slot;
    out = emit01(d, ZX_OP_TYPED_COMPARE, 5);
    out[0] = v->slot = reg01(d);
    out[1] = operand;
    out[2] = a[0];
    out[3] = x;
    out[4] = y;
    return 1;
  }
  if (op == ZX01_CONVERT || op == ZX01_BITS) {
    if (n != (op == ZX01_BITS ? 1u : 2u)) {
      return 0;
    }
    uint32_t source = a[n - 1], mode = op == ZX01_BITS ? 9 : a[0];
    uint32_t from = value_type01(d, source, "undefined conversion input");
    if (op == ZX01_CONVERT && mode >= 3 && mode <= 6 &&
        ((from == ZX01_I32 && type == ZX01_F64) ||
         (from == ZX01_F64 && type == ZX01_I32))) {
      return 0;
    }
    int ok;
    switch (mode) {
    case 0:
      ok = from == ZX01_I64 && type == ZX01_I32;
      break;
    case 1:
    case 2:
      ok = from == ZX01_I32 && type == ZX01_I64;
      break;
    case 3:
    case 4:
      ok = (from == ZX01_I32 || from == ZX01_I64) &&
           (type == ZX01_F32 || type == ZX01_F64);
      break;
    case 5:
    case 6:
      ok = (from == ZX01_F32 || from == ZX01_F64) &&
           (type == ZX01_I32 || type == ZX01_I64);
      break;
    case 7:
      ok = from == ZX01_F32 && type == ZX01_F64;
      break;
    case 8:
      ok = from == ZX01_F64 && type == ZX01_F32;
      break;
    case 9:
      ok = (from == ZX01_I32 && type == ZX01_F32) ||
           (from == ZX01_F32 && type == ZX01_I32) ||
           (from == ZX01_I64 && type == ZX01_F64) ||
           (from == ZX01_F64 && type == ZX01_I64);
      break;
    default:
      ok = 0;
    }
    require01(in, ok, "invalid conversion");
    uint32_t x = input01(d, source, from).slot;
    out = emit01(d, ZX_OP_TYPED_CONVERT, 5);
    out[0] = v->slot = reg01(d);
    out[1] = mode;
    out[2] = from;
    out[3] = type;
    out[4] = x;
    return 1;
  }
  if (type != ZX01_I64 && type != ZX01_F32) {
    return 0;
  }
  int unary = op == ZX01_NEG;
  int ok = type == ZX01_I64 ? unary || (op >= ZX01_ADD && op <= ZX01_ASHR &&
                                        op != ZX01_DIV && op != ZX01_FREM)
                            : unary || op == ZX01_ADD || op == ZX01_SUB ||
                                  op == ZX01_MUL || op == ZX01_DIV || op == ZX01_FREM;
  require01(in, ok && n == (unary ? 1u : 2u), "invalid typed operation");
  uint32_t x = input01(d, a[0], type).slot;
  uint32_t y = unary ? x : input01(d, a[1], type).slot;
  out = emit01(d, ZX_OP_TYPED, 5);
  out[0] = v->slot = reg01(d);
  out[1] = type;
  out[2] = op;
  out[3] = x;
  out[4] = y;
  return 1;
}

static void primitive01(Decode01 *d, uint32_t *a, uint32_t n, Value01 *v) {
  Reader *in = d->in;
  require01(in, n > 0, "missing intrinsic");
  uint32_t op = a[0];
  const char *roles = zx01_roles(op);
  require01(in, roles != NULL, "unknown intrinsic");
  int setter = zx01_setter(op);
  uint32_t argc = n - setter;
  int arity = zx_operand_counts[op];
  require01(in,
            (arity > 0 ? argc == (uint32_t)arity : argc >= (uint32_t)-arity) &&
                v->type == (setter ? ZX01_VOID : ZX01_DYN),
            "intrinsic signature mismatch");
  v->known = zx01_intrinsic_type(op, n > 1 ? a[1] : 0);
  switch (op) {
  case ZX_OP_GUARDED: {
    /* Includes destination, selector and callee. */
    static const unsigned char widths[] = {
        [ZX_GUARD_TRUTH] = 4,       [ZX_GUARD_INDEX] = 5,
        [ZX_GUARD_POSITIONAL] = 10, [ZX_GUARD_STORE] = 6,
        [ZX_GUARD_APPEND] = 6,      [ZX_GUARD_ITER_VALUE] = 4,
        [ZX_GUARD_RANGE_LIST] = 7,  [ZX_GUARD_SUM] = 5,
        [ZX_GUARD_MIN] = 4,         [ZX_GUARD_MAX] = 4,
        [ZX_GUARD_LENGTH] = 4,      [ZX_GUARD_RANGE_SUM] = 7,
        [ZX_GUARD_MAP_GET] = 6,     [ZX_GUARD_MAP_GET_DEFAULT] = 7,
        [ZX_GUARD_INT] = 4,         [ZX_GUARD_TEXT] = 4,
        [ZX_GUARD_BIT_AND] = 6,     [ZX_GUARD_BIT_OR] = 6,
        [ZX_GUARD_BIT_XOR] = 6,     [ZX_GUARD_LEFT_SHIFT] = 6,
        [ZX_GUARD_RIGHT_SHIFT] = 6, [ZX_GUARD_FLOAT] = 4,
        [ZX_GUARD_ABS] = 4,
    };
    if (a[1] == ZX_GUARD_TEXT_CHAIN) {
      require01(in, n >= 7 && n <= 5 + ZX_TEXT_CHAIN_LIMIT,
                "invalid guarded operation");
      break;
    }
    require01(in,
              a[1] == ZX_GUARD_MEMBER
                  ? n >= 6
                  : a[1] < sizeof widths &&
                        n == (a[1] <= ZX_GUARD_GE ? 6 : widths[a[1]]),
              "invalid guarded operation");
    break;
  }
  case ZX_OP_BINARY:
    require01(in, a[1] <= 20, "invalid binary selector");
    break;
  case ZX_OP_UNARY:
    require01(in, a[1] <= 3, "invalid unary selector");
    break;
  case ZX_OP_BUILTIN:
    require01(in, a[1] < ZX_BUILTIN_COUNT && a[1] != 23 && a[1] != 24,
              "invalid builtin");
    break;
  case ZX_OP_OBJECT:
  case ZX_OP_SPREAD_ARRAY:
    require01(in, (n - 1) % 2 == 0, "invalid pair list");
    break;
  case ZX_OP_SPREAD_OBJECT:
    require01(in, (n - 1) % 3 == 0, "invalid spread entries");
    break;
  case ZX_OP_CALL_SPREAD:
    require01(in, (n - 2) % 2 == 0, "invalid spread arguments");
    break;
  case ZX_OP_METHOD_SPREAD:
    require01(in, (n - 3) % 2 == 0, "invalid spread arguments");
    break;
  }
  uint32_t *args = emit01(d, op, argc);
  if (!setter) {
    args[0] = v->slot = reg01(d);
  }
  for (uint32_t k = 1; k < n; k++) {
    uint32_t x = a[k];
    char role = zx01_role(op, roles, k - 1);
    if (role == 'v') {
      x = input01(d, x, ZX01_DYN).slot;
    }
    if (role == 's' || (role == 'n' && x != UINT32_MAX)) {
      require01(in, x < d->text, "invalid text operand");
    }
    args[k - setter] = x;
  }
}

/* The first incoming edge can precede the target declaration. Record its
   signature, then check every predecessor and the declaration against it. */
static void signature01(Decode01 *d, Block01 *block, uint32_t n) {
  if (block->signature) {
    require01(d->in, n == block->params, "block parameter mismatch");
  } else {
    block->signature = 1;
    block->params = n;
    if (n) {
      block->types = alloc(n, sizeof *block->types);
    }
  }
}

static void parameter_type01(Decode01 *d, Block01 *b, unsigned i, uint32_t type) {
  require01(d->in,
            zx01_scalar(type) || type == ZX01_DYN || type == ZX01_TEXT ||
                type == ZX01_BYTES || type == ZX01_FN || type == ZX01_ARRAY ||
                type == ZX01_OBJECT || type == ZX01_NULL_VALUE,
            "unsupported block parameter type");
  require01(d->in, !b->types[i] || b->types[i] == type, "edge argument type mismatch");
  b->types[i] = type;
}

static void edge01(Decode01 *d, uint32_t *edge) {
  uint32_t target = edge[0];
  require01(d->in, target && target < d->blocks, "invalid branch target");
  Block01 *block = &d->cfg[d->block], *dest = &d->cfg[target];
  block->edges[block->count++] = target;
  signature01(d, dest, edge[1]);
  for (unsigned i = 0; i < edge[1]; i++) {
    uint32_t id = edge[2 + i];
    uint32_t type = value_type01(d, id, "undefined edge argument");
    Value01 value = input01(d, id, type);
    parameter_type01(d, dest, i, value.type);
    edge[2 + i] = value.slot;
  }
}

static void move01(Decode01 *d, uint32_t to, uint32_t from, uint32_t type) {
  if (from != to) {
    uint32_t *args = emit01(d, ZX_OP_MOVE, 2);
    args[0] = to;
    args[1] = from;
    d->result_types[d->fn->length - 1] = (unsigned char)type;
  }
}

/* All non-entry blocks reuse the same temporary slots. Snapshot sources
   that would have been overwritten by earlier destinations, including on
   self edges and cycles. The other moves need no intermediate storage. */
static void transfer01(Decode01 *d, uint32_t *edge) {
  uint32_t n = edge[1], *src = edge + 2, base = d->block ? d->base : d->reg;
  const uint32_t *types = d->cfg[edge[0]].types;
  require01(d->in, n <= UINT32_MAX - base, "edge register limit");
  uint32_t temp = d->reg > base + n ? d->reg : base + n;
  for (unsigned i = 0; i < n; i++) {
    if (src[i] >= base && src[i] < base + i) {
      require01(d->in, temp < UINT32_MAX, "edge register limit");
      move01(d, temp, src[i], types[i]);
      src[i] = temp++;
    }
  }
  if (temp > d->fn->registers) {
    d->fn->registers = temp;
  }
  if (temp > d->cfg[d->block].scratch) {
    d->cfg[d->block].scratch = temp;
  }
  for (unsigned i = 0; i < n; i++) {
    move01(d, base + i, src[i], types[i]);
  }
}

static void decode_op01(Decode01 *d, int last) {
  Reader *in = d->in;
  uint32_t op, type, n = instruction_header(in, &op, &type);
  const unsigned char *bytes = in->data + in->at;
  in->at += (size_t)n * 4;
  d->op_start = d->fn->length;
  require01(in, (op >= ZX01_JUMP) == last, "misplaced terminator");
  uint32_t small[8], *a = n <= 8 ? small : alloc(n, sizeof *a);
  for (uint32_t i = 0; i < n; i++) {
    a[i] = zx_image_word(bytes + (size_t)i * 4);
  }
  Value01 v = {.type = type};
  uint32_t *out;
#define SHAPE(t, len)                                                                  \
  require01(in, type == ZX01_##t && n == (len), "instruction signature mismatch")
#define VALUE(i, t) input01(d, a[i], ZX01_##t)
  switch (op) {
  case ZX01_LINE:
    SHAPE(VOID, 1);
    emit01(d, ZX_OP_LINE, 1)[0] = a[0];
    break;
  case ZX01_DEBUG_INFO:
    require01(in,
              !type && !d->block && !d->fn->length && n >= 2 &&
                  ((d->signature.pack == 1 && n - 2 < d->fn->captures) ||
                   (!d->signature.result && !d->signature.arity && n == 2)),
              "invalid function debug metadata");
    for (uint32_t i = 2; i < n; i++) {
      require01(in, a[i] < d->text, "invalid capture debug name");
    }
    d->fn->debug_info = alloc(n, sizeof *a);
    memcpy(d->fn->debug_info, a, (size_t)n * sizeof *a);
    d->fn->debug_info_count = n;
    break;
  case ZX01_DEBUG_SCOPE: {
    require01(in, !type && n >= 2 && !(n & 1) && d->fn->length && d->fn->debug_info,
              "invalid debug scope");
    uint32_t *scope = alloc(n, sizeof *scope);
    memcpy(scope, a, (size_t)n * sizeof *a);
    for (uint32_t i = 2; i < n; i += 2) {
      Value01 cell = input01(d, a[i + 1], ZX01_CELL);
      require01(in, a[i] < d->text && !cell.capture && cell.slot <= UINT32_MAX / 2,
                "invalid debug local");
      scope[i + 1] = (cell.slot << 1) | 1;
    }
    if (!d->fn->debug_scope) {
      d->fn->debug_scope = scope;
      d->fn->debug_scope_len = n;
    }
    break;
  }
  case ZX01_ENV_CELL:
    SHAPE(CELL, 0);
    require01(in, d->initializer && !d->block && !d->environment,
              "invalid chunk environment cell");
    /* A chunk can change its own environment through module() or setfenv().
       The initializer closure and all its instructions share this one cell. */
    d->environment = 1;
    v.capture = 1;
    v.slot = 0;
    break;
  case ZX01_UNDEFINED:
  case ZX01_NULL:
    SHAPE(DYN, 0);
    v.undefined = op == ZX01_UNDEFINED;
    emit01(d, op == ZX01_NULL ? ZX_OP_NULL : ZX_OP_UNDEFINED, 1)[0] = v.slot = reg01(d);
    break;
  case ZX01_CONST:
    if (type == ZX01_I64 || type == ZX01_F32) {
      require01(in, n == (type == ZX01_I64 ? 2u : 1u),
                "instruction signature mismatch");
      out = emit01(d, ZX_OP_TYPED_CONST, 4);
      out[0] = v.slot = reg01(d);
      out[1] = type;
      out[2] = a[0];
      out[3] = type == ZX01_I64 ? a[1] : 0;
      break;
    }
    if (type == ZX01_I32) {
      SHAPE(I32, 1);
      double value = a[0];
      uint64_t bits;
      memcpy(&bits, &value, sizeof bits);
      out = emit01(d, ZX_OP_NUMBER, 3);
      out[0] = v.slot = reg01(d);
      out[1] = (uint32_t)bits;
      out[2] = (uint32_t)(bits >> 32);
      break;
    }
    if (type == ZX01_BOOL) {
      SHAPE(BOOL, 1);
      require01(in, a[0] < 2, "invalid Boolean");
    } else {
      SHAPE(F64, 2);
    }
    out = emit01(d, type == ZX01_BOOL ? ZX_OP_BOOLEAN : ZX_OP_NUMBER, n + 1);
    out[0] = v.slot = reg01(d);
    memcpy(out + 1, a, n * 4);
    break;
  case ZX01_STRING:
    require01(in, n == 1 && type == ZX01_TEXT, "invalid literal type");
    require01(in, a[0] < d->text, "invalid literal");
    out = emit01(d, ZX_OP_STRING, 2);
    out[0] = v.slot = reg01(d);
    out[1] = a[0];
    break;
  case ZX01_CALL: {
    require01(in, n && n <= (UINT32_MAX - 1) / 2 && a[0] < d->program->function_count,
              "invalid direct call");
    /* Keep argument types after the execution operands until forward targets
       have been decoded. The runtime receives only registers and the ID. */
    out = emit01(d, ZX_OP_DIRECT, 2 * n + 1);
    out[0] = v.slot = reg01(d);
    out[1] = a[0];
    out[n + 1] = type;
    for (uint32_t i = 1; i < n; ++i) {
      uint32_t argument = value_type01(d, a[i], "undefined direct argument");
      out[i + 1] = input01(d, a[i], argument).slot;
      out[n + 1 + i] = argument;
    }
    break;
  }
  case ZX01_RESOURCE:
    SHAPE(BYTES, 1);
    out = emit01(d, ZX_OP_RESOURCE, 2);
    out[0] = v.slot = reg01(d);
    out[1] = a[0];
    break;
  case ZX01_HOST_BIND:
    SHAPE(FN, 1);
    require01(in, a[0] < d->import_count, "invalid host binding");
    out = emit01(d, d->imports[a[0]].op, 2);
    out[0] = v.slot = reg01(d);
    out[1] = d->imports[a[0]].name;
    break;
  case ZX01_RENEW: {
    SHAPE(VOID, 2);
    Value01 cell = VALUE(0, CELL);
    require01(in, !cell.capture, "cannot renew a capture");
    out = emit01(d, ZX_OP_LOCAL_NEW, 2);
    out[0] = cell.slot;
    out[1] = VALUE(1, DYN).slot;
    break;
  }
  case ZX01_BOX:
    SHAPE(DYN, 1);
    v.known = value_type01(d, a[0], "undefined box input");
    require01(in, v.known != ZX01_CELL && v.known != ZX01_DYN && v.known != ZX01_I64,
              "invalid box");
    v.slot = input01(d, a[0], v.known).slot;
    break;
  case ZX01_UNBOX:
    require01(in, n == 1 && type, "invalid unbox");
    if (VALUE(0, DYN).known == type) {
      v.slot = VALUE(0, DYN).slot;
      break;
    }
    /* An unproven input keeps the exact tag check at run time. */
    require01(in, type == ZX01_F64 || type == ZX01_BOOL, "unproven unbox");
    {
      uint32_t x = VALUE(0, DYN).slot;
      out = emit01(d, ZX_OP_TYPED_UNBOX, 3);
      out[0] = v.slot = reg01(d);
      out[1] = type;
      out[2] = x;
    }
    break;
  case ZX01_BITS:
    require01(in, typed01(d, op, type, a, n, &v), "invalid bit cast");
    break;
  case ZX01_LOAD: {
    require01(in, n == 2 && a[0] < ZX_LOAD_KINDS && type == zx01_load_type(a[0]),
              "invalid load");
    uint32_t address = VALUE(1, I32).slot;
    out = emit01(d, ZX_OP_TYPED_LOAD, 3);
    out[0] = v.slot = reg01(d);
    out[1] = a[0];
    out[2] = address;
    break;
  }
  case ZX01_STORE: {
    require01(in, n == 3 && !type && a[0] < ZX_STORE_KINDS, "invalid store");
    uint32_t address = VALUE(1, I32).slot;
    uint32_t value = input01(d, a[2], zx01_store_type(a[0])).slot;
    out = emit01(d, ZX_OP_TYPED_STORE, 3);
    out[0] = a[0];
    out[1] = address;
    out[2] = value;
    break;
  }
  case ZX01_MEMORY: {
    uint32_t types[3], result, operands[3];
    uint32_t count = n ? zx01_memory_shape(a[0], types, &result) : 0;
    require01(in, count && n == count + 1 && type == result,
              "invalid memory operation");
    for (uint32_t k = 0; k < 3; k++) {
      operands[k] = k < count ? input01(d, a[k + 1], types[k]).slot : operands[0];
    }
    out = emit01(d, ZX_OP_TYPED_MEMORY, 5);
    out[0] = v.slot = reg01(d);
    out[1] = a[0];
    memcpy(out + 2, operands, sizeof operands);
    break;
  }
  case ZX01_SELECT: {
    require01(in, n == 3 && type && type != ZX01_CELL, "invalid select");
    uint32_t c = VALUE(0, BOOL).slot;
    uint32_t x = input01(d, a[1], type).slot, y = input01(d, a[2], type).slot;
    out = emit01(d, ZX_OP_TYPED_SELECT, 4);
    out[0] = v.slot = reg01(d);
    out[1] = c;
    out[2] = x;
    out[3] = y;
    break;
  }
  case ZX01_ADD:
  case ZX01_SUB:
  case ZX01_MUL:
  case ZX01_DIV:
  case ZX01_FREM:
    if (typed01(d, op, type, a, n, &v)) {
      break;
    }
    if (op == ZX01_DIV || op == ZX01_FREM || type == ZX01_F64) {
      SHAPE(F64, 2);
      out = emit01(d, ZX_OP_BINARY, 4);
      out[0] = v.slot = reg01(d);
      out[1] = op == ZX01_DIV ? 3 : op == ZX01_FREM ? 4 : op - ZX01_ADD;
      out[2] = VALUE(0, F64).slot;
      out[3] = VALUE(1, F64).slot;
      break;
    }
    /* fall through */
  case ZX01_SDIV:
  case ZX01_UDIV:
  case ZX01_SREM:
  case ZX01_UREM:
  case ZX01_BAND:
  case ZX01_BOR:
  case ZX01_XOR:
  case ZX01_SHL:
  case ZX01_LSHR:
  case ZX01_ASHR:
  case ZX01_NEG:
  case ZX01_NOT:
  case ZX01_COMPARE:
  case ZX01_CONVERT: {
    if (typed01(d, op, type, a, n, &v)) {
      break;
    }
    uint32_t x, y, mode = 0;
    if (op == ZX01_NOT || (op == ZX01_NEG && type == ZX01_F64)) {
      require01(in, n == 1 && type == (op == ZX01_NOT ? ZX01_BOOL : ZX01_F64),
                "invalid unary type");
      out = emit01(d, ZX_OP_UNARY, 3);
      out[0] = v.slot = reg01(d);
      out[1] = op == ZX01_NEG;
      out[2] = input01(d, a[0], type).slot;
      break;
    }
    if (op == ZX01_CONVERT) {
      require01(in,
                n == 2 && a[0] >= 3 && a[0] <= 6 &&
                    type == (a[0] <= 4 ? ZX01_F64 : ZX01_I32),
                "invalid i32 conversion");
      mode = a[0];
      x = y = input01(d, a[1], mode <= 4 ? ZX01_I32 : ZX01_F64).slot;
    } else if (op == ZX01_COMPARE) {
      SHAPE(BOOL, 3);
      uint32_t operand = value_type01(d, a[1], "undefined comparison input");
      if (operand == ZX01_BOOL) {
        require01(in, a[0] < 2, "invalid comparison predicate");
        uint32_t x = input01(d, a[1], operand).slot, y = input01(d, a[2], operand).slot;
        out = emit01(d, ZX_OP_TYPED_COMPARE, 5);
        out[0] = v.slot = reg01(d);
        out[1] = ZX01_BOOL;
        out[2] = a[0];
        out[3] = x;
        out[4] = y;
        break;
      }
      if (operand == ZX01_F64) {
        require01(in, a[0] < 2 || (operand == ZX01_F64 && a[0] >= 10 && a[0] <= 13),
                  "invalid comparison predicate");
        out = emit01(d, ZX_OP_BINARY, 4);
        out[0] = v.slot = reg01(d);
        out[1] = a[0] < 2 ? 6 + a[0] : a[0] - 2;
        out[2] = input01(d, a[1], operand).slot;
        out[3] = input01(d, a[2], operand).slot;
        break;
      }
      require01(in, a[0] < 10, "invalid i32 predicate");
      mode = a[0];
      x = VALUE(1, I32).slot;
      y = VALUE(2, I32).slot;
    } else {
      SHAPE(I32, op == ZX01_NEG ? 1u : 2u);
      x = VALUE(0, I32).slot;
      y = op == ZX01_NEG ? x : VALUE(1, I32).slot;
    }
    out = emit01(d, ZX_OP_I32, 5);
    out[0] = v.slot = reg01(d);
    out[1] = op;
    out[2] = mode;
    out[3] = x;
    out[4] = y;
    break;
  }
  case ZX01_GLOBAL_GET:
  case ZX01_GLOBAL_SET: {
    int set = op == ZX01_GLOBAL_SET;
    require01(in, n == (set ? 3 : 2) && a[0] < d->program->module_count,
              "invalid global");
    ZxModule *m = &d->program->modules[a[0]];
    require01(in, a[1] < m->slots, "invalid global slot");
    uint32_t slot_type = m->types ? m->types[a[1]] : ZX01_DYN;
    require01(in, type == (set ? ZX01_VOID : slot_type), "invalid global type");
    if (a[0] != d->fn->module) {
      uint32_t i = 0;
      while (i < m->export_count && m->exports[i].slot != a[1]) {
        i++;
      }
      if (set || i == m->export_count) {
        zx_error("ZX01 private global %u.%u from module %u (write=%d)", a[0], a[1],
                 d->fn->module, set);
      }
    }
    out = emit01(d, set ? ZX_OP_GLOBAL_SET : ZX_OP_GLOBAL_GET, 3);
    if (!set) {
      *out++ = v.slot = reg01(d);
    }
    out[0] = a[0];
    out[1] = a[1];
    if (set) {
      out[2] = input01(d, a[2], slot_type).slot;
    }
    break;
  }
  case ZX01_NEW:
    SHAPE(CELL, 1);
    v.slot = d->fn->locals++;
    /* Entry executes once. Frame allocation has already cleared all slots
     * above the positional parameters to the undefined value. */
    if (!d->block && VALUE(0, DYN).undefined) {
      break;
    }
    out = emit01(d, ZX_OP_LOCAL_NEW, 2);
    out[0] = v.slot;
    out[1] = VALUE(0, DYN).slot;
    break;
  case ZX01_CAPTURE:
    SHAPE(CELL, 1);
    require01(in, a[0] < d->fn->captures, "invalid capture");
    v.slot = a[0];
    v.capture = 1;
    break;
  case ZX01_GET:
  case ZX01_SET: {
    int set = op == ZX01_SET;
    require01(in, n == (set ? 2 : 1) && type == (set ? ZX01_VOID : ZX01_DYN),
              "invalid cell operation");
    Value01 cell = VALUE(0, CELL);
    out = emit01(d,
                 cell.capture ? (set ? ZX_OP_CAPTURE_SET : ZX_OP_CAPTURE_GET)
                              : (set ? ZX_OP_LOCAL_SET : ZX_OP_LOCAL_GET),
                 2);
    if (set) {
      out[0] = cell.slot;
      out[1] = VALUE(1, DYN).slot;
    } else {
      out[0] = v.slot = reg01(d);
      out[1] = cell.slot;
    }
    break;
  }
  case ZX01_CLOSURE: {
    require01(in, n && type == ZX01_FN && a[0] < d->program->function_count,
              "invalid closure");
    for (uint32_t i = 1; i < n; i++) {
      Value01 cell = VALUE(i, CELL);
      out = emit01(d, cell.capture ? ZX_OP_CELL_CAPTURE : ZX_OP_CELL_LOCAL, 2);
      out[0] = a[i] = reg01(d);
      out[1] = cell.slot;
    }
    out = emit01(d, ZX_OP_CLOSURE, n + 1);
    out[0] = v.slot = reg01(d);
    memcpy(out + 1, a, n * 4);
    break;
  }
  case ZX01_ARGUMENT:
  case ZX01_REST:
    SHAPE(DYN, 2);
    require01(in, d->signature.pack && a[0] == 0, "invalid argument pack");
    out = emit01(d, op == ZX01_ARGUMENT ? ZX_OP_ARGUMENT : ZX_OP_VARARGS, 2);
    out[0] = v.slot = reg01(d);
    out[1] = a[1];
    break;
  case ZX01_INTRINSIC:
    primitive01(d, a, n, &v);
    break;
  case ZX01_BRANCH: {
    require01(in, !type && n >= 5 && a[2] <= n - 5 && a[4 + a[2]] == n - 5 - a[2],
              "invalid branch argument vectors");
    uint32_t condition = VALUE(0, BOOL).slot, *yes = a + 1, *no = a + 3 + a[2];
    edge01(d, yes);
    edge01(d, no);
    if (d->fn->length > d->cfg[d->block].start && d->block && !yes[1] && !no[1]) {
      ZxInstruction *prev = &d->fn->code[d->fn->length - 1];
      uint32_t *args = d->operands->words + (d->used - prev->count);
      if (prev->op == ZX_OP_UNARY && !args[1] && args[0] == condition) {
        condition = args[2];
        d->used -= prev->count;
        d->fn->length--;
        yes = a + 3;
        no = a + 1;
      }
    }
    out = emit01(d, ZX_OP_BRANCH, 2);
    out[0] = condition;
    out[1] = no[0];
    size_t destination = d->used - 1;
    transfer01(d, yes);
    if (no[1] || yes[0] != d->block + 1) {
      emit01(d, ZX_OP_JUMP, 1)[0] = yes[0];
    }
    if (no[1]) {
      /* An internal destination is an instruction offset above the range of
         block ids. Branch argument transfers run only on the chosen edge. */
      require01(in, d->fn->length <= UINT32_MAX - d->blocks, "edge offset limit");
      d->operands->words[destination] = d->blocks + d->fn->length;
      transfer01(d, no);
      if (no[0] != d->block + 1) {
        emit01(d, ZX_OP_JUMP, 1)[0] = no[0];
      }
    }
    break;
  }
  case ZX01_SCOPE_EXIT:
  case ZX01_JUMP:
    require01(in, !type && n >= 2 && a[1] == n - 2, "invalid jump arguments");
    edge01(d, a);
    transfer01(d, a);
    if (op == ZX01_SCOPE_EXIT) {
      require01(in, d->block != 0, "scope exit from entry");
      emit01(d, ZX_OP_CLEAR, 2)[0] = a[1];
      d->cfg[d->block].clear = d->fn->length;
    }
    if (a[0] != d->block + 1) {
      emit01(d, ZX_OP_JUMP, 1)[0] = a[0];
    }
    break;
  case ZX01_RETURN:
    require01(in, !type && n == (d->signature.result ? 1u : 0u), "wrong return type");
    if (!n) {
      v.slot = reg01(d);
      emit01(d, ZX_OP_UNDEFINED, 1)[0] = v.slot;
    }
    emit01(d, ZX_OP_RETURN, 1)[0] =
        n ? input01(d, a[0], d->signature.result).slot : v.slot;
    break;
  case ZX01_THROW:
    SHAPE(VOID, 1);
    emit01(d, ZX_OP_THROW, 1)[0] = VALUE(0, DYN).slot;
    break;
  default:
    zx_error("ZX01 unsupported opcode %u at byte %zu", op, in->at);
  }
#undef SHAPE
#undef VALUE
  if (type) {
    define01(d, v);
  } else if (op != ZX01_JUMP && op != ZX01_BRANCH && op != ZX01_RETURN &&
             op != ZX01_LINE && op != ZX01_SCOPE_EXIT && op != ZX01_CALL &&
             op != ZX01_STORE && op != ZX01_MEMORY) {
    d->nonscalar = 1;
  }
  if (a != small) {
    free(a);
  }
}

/* Only a closure can observe a cell's identity. A private cell can live in a
 * dedicated frame register across blocks. Keep captured locals and positional
 * arguments in the local array and preserve their aliasing and renewal. */
static void promote01(ZxFunction *fn) {
  if (fn->locals == fn->arity) {
    return;
  }
  uint32_t *slots = alloc(fn->locals, sizeof *slots);
  for (uint32_t i = 0; i < fn->length; i++) {
    const ZxInstruction *op = &fn->code[i];
    if (op->op == ZX_OP_CELL_LOCAL) {
      slots[op->args[1]] = 1;
    }
  }
  uint32_t locals = fn->arity;
  for (uint32_t i = fn->arity; i < fn->locals; i++) {
    slots[i] = slots[i] ? locals++ : UINT32_MAX;
  }
  uint32_t *regs = alloc(fn->locals, sizeof *regs);
  /* Rewrite the entry scope's pairs first, in declaration order, exactly as
     the function-start scope instruction used to resolve: a promoted local
     keeps its local encoding, a kept cell becomes a register reference. */
  if (fn->debug_scope) {
    for (uint32_t k = 2; k + 1 < fn->debug_scope_len; k += 2) {
      uint32_t id = fn->debug_scope[k + 1] >> 1;
      if (slots[id] == UINT32_MAX) {
        if (!regs[id]) {
          regs[id] = ++fn->registers;
        }
        fn->debug_scope[k + 1] = (regs[id] - 1) << 1;
      } else {
        fn->debug_scope[k + 1] = (slots[id] << 1) | 1;
      }
    }
  }
  for (uint32_t i = 0; i < fn->length; i++) {
    ZxInstruction *op = &fn->code[i];
    uint32_t *slot;
    if (op->op == ZX_OP_LOCAL_NEW || op->op == ZX_OP_LOCAL_SET) {
      slot = &op->args[0];
    } else if (op->op == ZX_OP_LOCAL_GET || op->op == ZX_OP_CELL_LOCAL) {
      slot = &op->args[1];
    } else {
      continue;
    }
    uint32_t id = *slot;
    if (slots[id] != UINT32_MAX) {
      *slot = slots[id];
    } else {
      if (!regs[id]) {
        regs[id] = ++fn->registers;
      }
      *slot = regs[id] - 1;
      op->op = ZX_OP_MOVE;
    }
  }
  fn->locals = locals;
  free(regs);
  free(slots);
}

static void blocks01(Decode01 *d) {
  Reader *in = d->in;
  ZxFunction *fn = d->fn;
  uint32_t base = 0;
  for (d->block = 0; d->block < d->blocks; d->block++) {
    d->reg = base;
    d->cfg[d->block].start = fn->length;
    d->cfg[d->block].scratch = base;
    d->cfg[d->block].clear = 0;
    uint32_t params = vector01(in, 4);
    if (d->block) {
      signature01(d, &d->cfg[d->block], params);
    } else {
      require01(in, params == d->signature.arity, "block parameter mismatch");
    }
    for (uint32_t i = 0; i < params; i++) {
      uint32_t type = word(in);
      d->op_start = fn->length;
      if (d->block) {
        parameter_type01(d, &d->cfg[d->block], i, type);
        define01(d, (Value01){.type = type, .slot = reg01(d)});
        continue;
      }
      require01(in, type == zx_image_word(d->signature.types + 4 * i),
                "incorrect argument type");
      /* Argument projections read the incoming vector directly. Creating a
       * second pack here allocates an unused array on every Lua call. */
      if (d->signature.pack) {
        define01(d, (Value01){.type = ZX01_DYN, .slot = UINT32_MAX});
        continue;
      }
      if (type == ZX01_I64 || type == ZX01_F32) {
        uint32_t *arg = emit01(d, ZX_OP_TYPED_ARGUMENT, 3);
        arg[0] = reg01(d);
        arg[1] = i;
        arg[2] = type;
        define01(d, (Value01){.type = type, .slot = arg[0]});
        continue;
      }
      uint32_t *arg =
          emit01(d, type == ZX01_I32 ? ZX_OP_I32_ARGUMENT : ZX_OP_ARGUMENT, 2);
      arg[0] = reg01(d);
      arg[1] = i;
      define01(d, (Value01){.type = type, .slot = arg[0]});
    }
    uint32_t ops = vector01(in, 4);
    require01(in, ops > 0, "empty block");
    for (uint32_t i = 0; i < ops; i++) {
      decode_op01(d, i + 1 == ops);
    }
    if (d->reg > d->cfg[d->block].scratch) {
      d->cfg[d->block].scratch = d->reg;
    }
    if (!d->block) {
      d->base = base = d->reg;
    }
  }
}

/* A scratch slot can retain a value from an ordinary predecessor, including a
 * longer loop iteration. Propagate the greatest possibly occupied end across
 * the CFG. Scope exits kill the suffix after their transferred parameters;
 * parallel-copy snapshots are included in each block's scratch high-water.
 * Entry values, shared definitions and promoted cells are outside this range. */
static void clear_ranges01(Decode01 *d, uint32_t *work) {
  int any = 0;
  for (uint32_t i = 0; i < d->blocks; i++) {
    d->cfg[i].seen = 0;
    d->cfg[i].high = 0;
    any |= d->cfg[i].clear != 0;
  }
  if (!any) {
    return;
  }
  /* seen bit 0 means reached, bit 1 means queued. A block with an empty
   * incoming range still has to be visited to account for its own writes. */
  uint32_t head = 0, tail = d->blocks == 1 ? 0 : 1, count = 1;
  work[0] = 0;
  d->cfg[0].seen = 3;
  while (count) {
    Block01 *b = &d->cfg[work[head]];
    head = head + 1 == d->blocks ? 0 : head + 1;
    count--;
    b->seen &= ~2;
    uint32_t high = b->high > b->scratch ? b->high : b->scratch;
    if (b->clear) {
      uint32_t keep = d->fn->code[b->clear - 1].args[0];
      high = high < keep ? high : keep;
    }
    for (uint32_t k = 0; k < b->count; k++) {
      Block01 *next = &d->cfg[b->edges[k]];
      if (!(next->seen & 1) || high > next->high) {
        next->high = high;
        if (!(next->seen & 2)) {
          work[tail] = b->edges[k];
          tail = tail + 1 == d->blocks ? 0 : tail + 1;
          count++;
        }
        next->seen |= 3;
      }
    }
  }
  for (uint32_t i = 0; i < d->blocks; i++) {
    Block01 *b = &d->cfg[i];
    if (b->clear) {
      uint32_t *args = d->fn->code[b->clear - 1].args;
      uint32_t high = b->high > b->scratch ? b->high : b->scratch;
      args[1] = high > args[0] ? high - args[0] : 0;
    }
  }
}

static void body01(Decode01 *d) {
  Reader *in = d->in;
  ZxFunction *fn = d->fn;
  d->blocks = vector01(in, 12);
  require01(in, d->blocks > 0, "empty function");
  d->cfg = alloc(d->blocks, sizeof *d->cfg);
  d->body_start = in->at;
  blocks01(d);
  uint32_t *work = alloc(d->blocks, sizeof *work), end = 1;
  d->cfg[0].seen = 1;
  for (uint32_t i = 0; i < end; i++) {
    Block01 *b = &d->cfg[work[i]];
    for (uint32_t k = 0; k < b->count; k++) {
      uint32_t j = b->edges[k];
      if (!d->cfg[j].seen) {
        work[end++] = j;
        d->cfg[j].seen = 1;
      }
    }
  }
  require01(in, end == d->blocks, "unreachable block");
  uint32_t temporaries = fn->registers;
  if (d->shared) {
    /* Local temporaries overlap between blocks. Give only shared definitions
       a persistent home beyond both the scratch range and parallel copies.
       Cells already live in stable slots. Re-emit after the graph is known. */
    d->dom = dominators01(d, work);
    for (uint32_t i = 0; i < d->count; ++i) {
      if (d->values[i].saved) {
        require01(in, fn->registers < UINT32_MAX, "shared register limit");
        d->values[i].saved = ++fn->registers;
      }
    }
    d->used = 0;
    for (uint32_t i = 0; i < d->blocks; ++i) {
      d->cfg[i].count = 0;
    }
    fn->length = d->environment = 0;
    fn->locals = fn->arity;
    d->declared = d->count;
    d->count = 0;
    in->at = d->body_start;
    blocks01(d);
    free(d->dom);
  }
  /* Keep writable operands next to the final instructions. Resolve pointers
     only now, when neither the code nor the word buffer can move again. */
  size_t bytes = d->used * sizeof(uint32_t);
  require01(in, fn->length <= (SIZE_MAX - bytes) / sizeof *fn->code, "code limit");
  ZxInstruction *code = realloc(fn->code, fn->length * sizeof *code + bytes);
  if (!code) {
    zx_error("out of memory");
  }
  fn->code = code;
  fn->packed_operands = 1;
  uint32_t *operands = (uint32_t *)(code + fn->length);
  memcpy(operands, d->operands->words, bytes);
  for (uint32_t i = 0; i < fn->length; i++) {
    ZxInstruction *op = &fn->code[i];
    op->args = operands;
    operands += op->count;
    /* Block temporaries share one range. A scope exit releases the entire
       range, including stale slots from a longer predecessor. Entry values
       and promoted cells are outside the range. */
    if (op->op == ZX_OP_CLEAR) {
      op->args[0] += d->base;
      op->args[1] = temporaries - op->args[0];
    }
    if (op->op == ZX_OP_JUMP || op->op == ZX_OP_BRANCH) {
      uint32_t *dest = &op->args[op->op == ZX_OP_BRANCH];
      *dest = *dest < d->blocks ? d->cfg[*dest].start : *dest - d->blocks;
    }
  }
  clear_ranges01(d, work);
  promote01(fn);
  free(work);
  for (uint32_t i = 1; i < d->blocks; i++) {
    free(d->cfg[i].types);
  }
  free(d->cfg);
}

/* Compare names by their code units even when two different string ids
 * designate the same name. Set capacity is twice the declaration count. */
static void name01(Reader *in, const ZxProgram *p, uint32_t id, uint32_t *set,
                   size_t count) {
  ZxHeap *key = p->strings[id].heap;
  require01(in, key->length != 0, "empty name");
  for (size_t i = 0; i < key->length; i++) {
    require01(in, key->text[i] != 0, "NUL in name");
  }
  size_t slot = zx_string_hash(key) % (count * 2);
  while (set[slot]) {
    ZxHeap *other = p->strings[set[slot] - 1].heap;
    require01(in,
              key->length != other->length ||
                  memcmp(key->text, other->text, key->length * sizeof *key->text),
              "duplicate name");
    slot = (slot + 1) % (count * 2);
  }
  set[slot] = id + 1;
}

static void resolve_call01(Reader *in, ZxProgram *p, ZxInstruction *op,
                           const Signature01 *s) {
  uint32_t *a = op->args, id = a[1], n = (op->count - 3) / 2;
  const ZxFunction *target = p->functions + id;
  require01(in,
            !target->captures && p->modules[target->module].init != id && !s->pack &&
                !s->async,
            "invalid direct call target");
  require01(in, s->arity == n && s->result == a[n + 2], "direct signature mismatch");
  for (uint32_t i = 0; i < n; ++i) {
    require01(in, zx_image_word(s->types + 4 * i) == a[n + 3 + i],
              "direct argument type mismatch");
  }
  op->count = n + 2;
  /* Keep the owner's trivial accessors as single register operations. A
     resident image may not have decoded the target yet; its body resolves
     without the inline, which the accessor shape preserves anyway. */
  const ZxInstruction *body = target->code;
  if (!n && body && s->result == ZX01_DYN && target->length == 2 &&
      body[0].op == ZX_OP_GLOBAL_GET && body[1].op == ZX_OP_RETURN &&
      body[0].args[0] == body[1].args[0]) {
    op->op = ZX_OP_GLOBAL_GET;
    op->count = 3;
    a[1] = body[0].args[1];
    a[2] = body[0].args[2];
  } else if (n == 1 && !s->result && target->parameters[0] == 255 &&
             target->length == 4 && body[0].op == ZX_OP_ARGUMENT &&
             body[1].op == ZX_OP_GLOBAL_SET && body[1].args[2] == body[0].args[0] &&
             body[2].op == ZX_OP_UNDEFINED && body[3].op == ZX_OP_RETURN &&
             body[2].args[0] == body[3].args[0]) {
    op->op = ZX_OP_GLOBAL_SET;
    a[0] = body[1].args[0];
    a[1] = body[1].args[1];
  }
}

/* Decodes one resident-image function on its first call. The eager header
   pass already filled module, name, captures, arity, parameters, signature
   and result; only the body still reads the wire. Runs under the decode
   gate (see zx_lazy_function), never while guest code executes. */
static void decode_function01(ZxRuntime *r, uint32_t index) {
  ZxProgram *p = &r->program;
  ZxImageReader *reader = p->reader;
  ZxFunction *f = &p->functions[index];
  Reader in = {reader->image, reader->size, f->body};
  Words01 operands = {0};
  int initializer = p->modules[f->module].init == index;
  Signature01 s = reader->sig[f->wire_signature];
  Decode01 d = {.in = &in,
                .operands = &operands,
                .initializer = initializer,
                .runtime = r,
                .imports = reader->imports,
                .import_count = reader->import_count,
                .blobs = reader->blobs,
                .program = p,
                .fn = f,
                .signature = s,
                .text = reader->text};
  body01(&d);
  free(operands.words);
  if (!d.nonscalar && !d.environment && !f->captures && !s.pack && !s.async &&
      !initializer && (!s.result || zx01_scalar(s.result))) {
    f->types = alloc((size_t)f->arity + 1 + f->length, 1);
    for (uint32_t k = 0; k < f->arity; k++) {
      f->types[k] = (unsigned char)zx_image_word(s.types + 4 * k);
    }
    f->types[f->arity] = (unsigned char)s.result;
    memcpy(f->types + f->arity + 1, d.result_types, f->length);
  }
  free(d.result_types);
  free(d.values);
  if (d.environment) {
    f->captures = 1;
    f->result = ZX_RESULT_PACK;
  }
  for (uint32_t j = 0; j < f->length; j++) {
    ZxInstruction *op = &f->code[j];
    if (op->op == ZX_OP_DIRECT) {
      /* Signature checks read the retained table; a target that has not
         decoded yet keeps the plain call and skips the accessor inline. */
      resolve_call01(&in, p, op,
                     &reader->sig[p->functions[op->args[1]].wire_signature]);
    }
    if (op->op == ZX_OP_CLOSURE) {
      ZxFunction *target = &p->functions[op->args[1]];
      require01(&in, p->modules[target->module].init != op->args[1],
                "cannot capture a module initializer");
      require01(&in, target->captures == op->count - 2, "capture count mismatch");
    }
    if (op->op == ZX_OP_RESOURCE) {
      require01(&in, op->args[1] < p->resource_count, "invalid resource index");
    }
  }
  /* A scalar function stays scalar only while each direct callee is too; a
     callee still undecoded keeps this one non-scalar until both exist. */
  for (uint32_t j = 0; f->types && j < f->length; j++) {
    const ZxInstruction *op = &f->code[j];
    if (op->op == ZX_OP_DIRECT && !p->functions[op->args[1]].types) {
      free(f->types);
      f->types = NULL;
    }
  }
}

static void load01(ZxRuntime *r, Reader *in, ZxImageLayout *layout,
                   const ZxImageBindings *bindings, int lazy) {
  in->at = 4;
  uint32_t rev = word(in);
  require01(in, rev == ZX_IMAGE_VERSION || rev == ZX_IMAGE_REV_TYPES,
            "unsupported revision");
  if (layout) {
    layout->version = rev;
  }
  require01(in, word(in) == in->length, "size mismatch");
  require01(in, word(in) == 0, "unsupported features");
  ZxProgram *p = &r->program;
  if (lazy) {
    /* A resident image: lazy decode reads the wire bodies in place and
       resource payloads alias the bytes for the runtime's lifetime. */
    p->mapped = in->data;
    p->mapped_size = in->length;
  }
  uint32_t text = vector01(in, 4);
  Blob01 *blobs = NULL;
  uint32_t blob_count = 0;
  for (int pool = 0; pool < 2; pool++) {
    uint32_t n = pool ? vector01(in, 4) : text;
    require01(in, n <= SIZE_MAX / sizeof(ZxValue) - p->string_count, "literal limit");
    if (pool) {
      blob_count = n;
      blobs = alloc(n, sizeof *blobs);
    }
    ZxValue *items = alloc(p->string_count + n, sizeof *items);
    if (p->string_count) {
      memcpy(items, p->strings, p->string_count * sizeof *items);
    }
    free(p->strings);
    p->strings = items;
    for (uint32_t i = 0; i < n; i++) {
      uint32_t len = vector01(in, pool ? 1 : 2);
      ZxValue v = {0};
      if (pool) {
        blobs[i] = (Blob01){len, in->at};
        in->at += len;
      } else {
        v = zx_heap_value(r, ZX_STRING, len);
        for (uint32_t j = 0; j < len; j++) {
          uint16_t unit = in->data[in->at++];
          unit |= (uint16_t)in->data[in->at++] << 8;
          v.heap->text[j] = unit;
        }
      }
      while (in->at % 4) {
        require01(in, in->at < in->length && !in->data[in->at++], "invalid padding");
      }
      p->strings[p->string_count++] = v;
    }
  }
  uint32_t ns = vector01(in, 12);
  Signature01 *sig = alloc(ns, sizeof *sig);
  for (uint32_t i = 0; i < ns; i++) {
    Signature01 *s = &sig[i];
    s->arity = vector01(in, 4);
    s->types = in->data + in->at;
    for (uint32_t k = 0; k < s->arity; k++) {
      parameter01(word(in));
    }
    s->result = word(in);
    s->pack = word(in);
    if (s->pack == 3) {
      require01(in, s->result == ZX01_DYN, "invalid async result");
      s->async = 1;
      s->pack = 0;
    }
    if (s->result) {
      parameter01(s->result);
    }
    require01(in,
              !s->pack ||
                  (s->pack <= 2 && s->arity == 1 &&
                   zx_image_word(s->types) == ZX01_DYN && s->result == ZX01_DYN),
              "invalid function signature");
  }
  /* Rev 2 carries the public type descriptor table between the signature
     and import tables. Entries are self-delimiting by tag; an entry's
     index is its word offset, and children always precede their parents. */
  if (rev >= ZX_IMAGE_REV_TYPES) {
    uint32_t entries = vector01(in, 8), capacity = 0, words = 0;
    uint32_t *desc = NULL;
    for (uint32_t i = 0; i < entries; i++) {
      uint32_t tag_at = words, tag = word(in);
      require01(in, !(tag >> 16), "reserved descriptor bits");
      if (words == capacity) {
        desc = grow01(desc, &capacity, sizeof *desc);
      }
      desc[words++] = tag;
      uint32_t tag_id = tag & 0xffffu;
      if (tag_id == ZX_TYPE_SCALAR) {
        uint32_t kind = word(in);
        require01(in, kind <= ZX_TYPE_TOP, "invalid descriptor kind");
        if (words == capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = kind;
      } else if (tag_id == ZX_TYPE_ARRAY) {
        uint32_t element = word(in);
        require01(in, element < tag_at, "invalid descriptor element");
        if (words == capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = element;
      } else if (tag_id == ZX_TYPE_OBJECT) {
        uint32_t name = word(in), count = word(in);
        require01(in, name == UINT32_MAX || name < p->string_count,
                  "invalid record name");
        require01(in, count <= (in->length - in->at) / 12, "invalid record fields");
        while (words + 2 > capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = name;
        desc[words++] = count;
        for (uint32_t k = 0; k < count; k++) {
          uint32_t field = word(in), ref = word(in), flags = word(in);
          require01(in, field < p->string_count, "invalid field name");
          require01(in, ref < tag_at, "invalid field descriptor");
          /* Record fields carry optional (bit 0) and readonly (bit 1). */
          require01(in, (flags & ~3u) == 0, "invalid field flags");
          while (words + 3 > capacity) {
            desc = grow01(desc, &capacity, sizeof *desc);
          }
          desc[words++] = field;
          desc[words++] = ref;
          desc[words++] = flags;
        }
      } else if (tag_id == ZX_TYPE_FUNCTION) {
        uint32_t count = word(in);
        /* Every parameter plus the result and flags words must still fit. */
        require01(in, count + 2 <= (in->length - in->at) / 4,
                  "invalid parameter count");
        if (words == capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = count;
        for (uint32_t k = 0; k < count + 1; k++) {
          uint32_t ref = word(in);
          require01(in, ref < tag_at, "invalid function descriptor");
          if (words == capacity) {
            desc = grow01(desc, &capacity, sizeof *desc);
          }
          desc[words++] = ref;
        }
        uint32_t flags = word(in);
        require01(in, (flags & ~0x13u) == 0, "invalid function flags");
        if (words == capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = flags;
        if (flags & ZX_TYPE_FN_PARAM_FLAGS) {
          /* The optional-parameter mask rides behind the flags word and
             belongs to the same descriptor entry: the bind pass reads it
             right after the flags to place the first optional parameter. */
          uint32_t param_flags = word(in);
          require01(in, param_flags < (1u << count), "invalid parameter flags");
          if (words == capacity) {
            desc = grow01(desc, &capacity, sizeof *desc);
          }
          desc[words++] = param_flags;
        }
      } else if (tag_id == ZX_TYPE_UNION) {
        uint32_t count = word(in);
        require01(in, count <= (in->length - in->at) / 4, "invalid union members");
        if (words == capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = count;
        for (uint32_t k = 0; k < count; k++) {
          uint32_t member = word(in);
          require01(in, member < tag_at, "invalid union member");
          if (words == capacity) {
            desc = grow01(desc, &capacity, sizeof *desc);
          }
          desc[words++] = member;
        }
      } else if (tag_id == ZX_TYPE_NAMED) {
        uint32_t name = word(in);
        require01(in, name < p->string_count, "invalid named type");
        if (words == capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = name;
      } else if (tag_id == ZX_TYPE_ALIAS) {
        uint32_t name = word(in), target = word(in);
        require01(in, name < p->string_count, "invalid alias name");
        require01(in, target < tag_at, "invalid alias target");
        if (words + 2 > capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = name;
        desc[words++] = target;
      } else if (tag_id == ZX_TYPE_LITERAL) {
        uint32_t kind = word(in), value = word(in);
        require01(in, kind >= 1 && kind <= 3, "invalid literal kind");
        require01(in, value < p->string_count, "invalid literal value");
        if (words + 2 > capacity) {
          desc = grow01(desc, &capacity, sizeof *desc);
        }
        desc[words++] = kind;
        desc[words++] = value;
      } else {
        require01(in, 0, "invalid descriptor tag");
      }
    }
    p->descriptor_count = entries;
    p->descriptor_words = words;
    p->descriptors = desc;
  }
  uint32_t import_count = vector01(in, 16);
  Binding01 *imports = alloc(import_count, sizeof *imports);
  uint32_t *operations = alloc(import_count, 6 * sizeof(uint32_t));
  for (uint32_t i = 0; i < import_count; i++) {
    ZxValue interface = p->strings[index01(in, text)];
    uint32_t name = index01(in, text);
    ZxValue abi = p->strings[index01(in, text)];
    Signature01 signature = sig[index01(in, ns)];
    int provider = 0;
    int android = 0;
    while (provider < 3 && !equal01(interface, zx01_interfaces[provider])) {
      if (provider && equal01(interface, zx01_android_interfaces[provider])) {
        android = 1;
        break;
      }
      provider++;
    }
    require01(in, provider < 3 && equal01(abi, "1") && signature.pack == 1,
              "unsupported host ABI");
    name01(in, p, name, operations + 2 * (size_t)provider * import_count, import_count);
    imports[i] = (Binding01){zx01_bindings[provider], name, android};
  }
  free(operations);
  if (layout) {
    layout->modules = in->at;
    zx_sha256_hex((const char *)in->data, in->length, layout->digest);
  }
  p->module_count = vector01(in, 20);
  p->modules = alloc(p->module_count, sizeof *p->modules);
  uint32_t *identities = alloc(p->module_count, 2 * sizeof(uint32_t));
  if (layout) {
    layout->module_offsets = alloc(p->module_count, sizeof(size_t));
  }
  for (uint32_t i = 0; i < p->module_count; i++) {
    if (layout) {
      layout->module_offsets[i] = in->at;
    }
    ZxModule *m = &p->modules[i];
    m->id = index01(in, text);
    name01(in, p, m->id, identities, p->module_count);
    m->init = word(in);
    uint32_t deps = vector01(in, 4);
    for (uint32_t k = 0; k < deps; k++) {
      index01(in, p->module_count);
    }
    m->slots = vector01(in, 4);
    m->globals = alloc(m->slots, sizeof *m->globals);
    for (uint32_t k = 0; k < m->slots; k++) {
      uint32_t type = word(in);
      require01(in,
                type == ZX01_DYN || type == ZX01_I32 || type == ZX01_I64 ||
                    type == ZX01_F32 || type == ZX01_F64,
                "unsupported global type");
      if (type != ZX01_DYN) {
        if (!m->types) {
          m->types = alloc(m->slots, 1);
          memset(m->types, ZX01_DYN, m->slots);
        }
        m->types[k] = (unsigned char)type;
      }
    }
    m->export_count = vector01(in, 12);
    m->exports = alloc(m->export_count, sizeof *m->exports);
    uint32_t *names = alloc(m->export_count, 2 * sizeof(uint32_t));
    for (uint32_t j = 0; j < m->export_count; j++) {
      ZxExport *e = &m->exports[j];
      e->name = index01(in, text);
      name01(in, p, e->name, names, m->export_count);
      e->slot = index01(in, m->slots);
      e->type = 255;
      if (rev >= ZX_IMAGE_REV_TYPES) {
        uint32_t w = word(in);
        require01(in, w == UINT32_MAX || w < p->descriptor_words,
                  "invalid export descriptor");
        e->descriptor = w;
      } else {
        require01(in, word(in) == UINT32_MAX, "unsupported typed export");
        e->descriptor = UINT32_MAX;
      }
    }
    free(names);
  }
  free(identities);
  if (layout) {
    layout->functions = in->at;
  }
  p->function_count = vector01(in, 32);
  p->functions = alloc(p->function_count, sizeof *p->functions);
  Words01 operands = {0};
  /* Only the scratch storage crosses function boundaries. Every SSA record
     is assigned in full before use, including forward declarations. */
  Value01 *values = NULL;
  uint32_t capacity = 0;
  const Signature01 **signatures =
      lazy ? NULL : alloc(p->function_count, sizeof *signatures);
  if (layout) {
    layout->function_offsets = alloc(p->function_count, sizeof(size_t));
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    if (layout) {
      layout->function_offsets[i] = in->at;
    }
    ZxFunction *f = &p->functions[i];
    f->module = index01(in, p->module_count);
    f->name = index01(in, text);
    uint32_t signature_index = index01(in, ns);
    Signature01 s = sig[signature_index];
    f->wire_signature = signature_index;
    if (signatures) {
      signatures[i] = &sig[signature_index];
    }
    f->captures = word(in);
    f->arity = s.pack ? 0 : s.arity;
    f->locals = f->arity;
    f->parameters = alloc(f->arity, 1);
    int lossy = !s.pack &&
                (s.result == ZX01_I32 || s.result == ZX01_I64 || s.result == ZX01_F32);
    for (uint32_t k = 0; k < f->arity; k++) {
      uint32_t type = zx_image_word(s.types + 4 * k);
      f->parameters[k] = parameter01(type);
      lossy |= type == ZX01_I32 || type == ZX01_I64 || type == ZX01_F32;
    }
    if (lossy) {
      f->signature = alloc(f->arity + 1, 1);
      for (uint32_t k = 0; k < f->arity; k++) {
        f->signature[k] = (unsigned char)zx_image_word(s.types + 4 * k);
      }
      f->signature[f->arity] = (unsigned char)s.result;
    }
    f->result = s.async       ? ZX_RESULT_ASYNC
                : s.pack == 1 ? ZX_RESULT_PACK
                : s.result    ? parameter01(s.result)
                              : ZX_VOID;
    int initializer = p->modules[f->module].init == i;
    if (initializer) {
      require01(in, !f->captures && !s.arity && !s.result && !s.pack && !s.async,
                "initializer must be () -> void");
    }
    if (lazy && !initializer) {
      /* Decode on first call: record where the body starts and walk past it.
         Initializers stay eager — library probes read their code directly. */
      f->body = in->at;
      skip_body01(in);
      continue;
    }
    Decode01 d = {.in = in,
                  .operands = &operands,
                  .values = values,
                  .capacity = capacity,
                  .initializer = initializer,
                  .runtime = r,
                  .imports = imports,
                  .import_count = import_count,
                  .blobs = blobs,
                  .program = p,
                  .fn = f,
                  .signature = s,
                  .text = text};
    body01(&d);
    values = d.values;
    capacity = d.capacity;
    if (!d.nonscalar && !d.environment && !f->captures && !s.pack && !s.async &&
        !initializer && (!s.result || zx01_scalar(s.result))) {
      f->types = alloc((size_t)f->arity + 1 + f->length, 1);
      for (uint32_t k = 0; k < f->arity; k++) {
        f->types[k] = (unsigned char)zx_image_word(s.types + 4 * k);
      }
      f->types[f->arity] = (unsigned char)s.result;
      memcpy(f->types + f->arity + 1, d.result_types, f->length);
    }
    free(d.result_types);
    if (d.environment) {
      f->captures = 1;
      f->result = ZX_RESULT_PACK;
    }
    if (layout) {
      layout->blocks += d.blocks;
      layout->values += d.count;
    }
  }
  free(values);
  free(operands.words);
  for (uint32_t i = 0; i < p->module_count; i++) {
    uint32_t id = p->modules[i].init;
    require01(in, id < p->function_count, "invalid initializer");
    ZxFunction *f = &p->functions[id];
    require01(in, f->module == i, "initializer belongs to another module");
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    ZxFunction *f = &p->functions[i];
    for (uint32_t j = 0; j < f->length; j++) {
      ZxInstruction *op = &f->code[j];
      if (op->op == ZX_OP_DIRECT) {
        /* A lazy caller resolves against the retained signature table; the
           callee's body is only needed for the trivial-accessor inline. */
        resolve_call01(in, p, op,
                       lazy ? &sig[p->functions[op->args[1]].wire_signature]
                            : signatures[op->args[1]]);
      }
      if (op->op == ZX_OP_CLOSURE) {
        ZxFunction *target = &p->functions[op->args[1]];
        require01(in, p->modules[target->module].init != op->args[1],
                  "cannot capture a module initializer");
        require01(in, target->captures == op->count - 2, "capture count mismatch");
      }
    }
  }
  /* A scalar function stays scalar only while each direct callee is too. */
  for (int changed = 1; changed;) {
    changed = 0;
    for (uint32_t i = 0; i < p->function_count; i++) {
      ZxFunction *f = &p->functions[i];
      for (uint32_t j = 0; f->types && j < f->length; j++) {
        const ZxInstruction *op = &f->code[j];
        if (op->op == ZX_OP_DIRECT && !p->functions[op->args[1]].types) {
          free(f->types);
          f->types = NULL;
          changed = 1;
        }
      }
    }
  }
  if (lazy) {
    /* Keep the decode tables for first-call decoding. */
    ZxImageReader *reader = alloc(1, sizeof *reader);
    *reader = (ZxImageReader){in->data, in->length,   sig,        imports, blobs,
                              ns,       import_count, blob_count, text};
    p->reader = reader;
  } else {
    free(signatures);
    free(sig);
  }
  if (layout) {
    layout->resources = in->at;
  }
  p->resource_count = vector01(in, 8);
  p->resources = alloc(p->resource_count, sizeof *p->resources);
  if (layout) {
    layout->resource_payloads = alloc(p->resource_count, sizeof(size_t));
  }
  for (uint32_t i = 0; i < p->resource_count; i++) {
    ZxResource *resource = &p->resources[i];
    ZxHeap *mime = p->strings[index01(in, text)].heap;
    Blob01 b = blobs[index01(in, blob_count)];
    resource->mime = alloc(mime->length + 1, 1);
    int slash = 0;
    for (size_t j = 0; j < mime->length; j++) {
      uint16_t c = mime->text[j];
      if (c == '/' && j && j + 1 < mime->length && !slash) {
        slash = 1;
      } else {
        require01(in,
                  (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                      c == '+' || c == '-',
                  "invalid MIME");
      }
      resource->mime[j] = (char)c;
    }
    require01(in, slash, "invalid MIME");
    resource->length = b.len;
    if (p->mapped) {
      /* The image stays resident: read the payload in place. */
      resource->bytes = (unsigned char *)(in->data + b.offset);
    } else {
      resource->bytes = alloc(b.len, 1);
      memcpy(resource->bytes, in->data + b.offset, b.len);
    }
    if (layout) {
      layout->resource_payloads[i] = b.offset;
    }
  }
  if (!lazy) {
    free(blobs);
  }
  for (uint32_t i = text; i < p->string_count; i++) {
    if (!p->strings[i].heap) {
      p->strings[i] = zx_heap_value(r, ZX_STRING, 0);
    }
  }
  /* Undecoded functions check their resource indices when they decode. */
  for (uint32_t i = 0; i < p->function_count; i++) {
    ZxFunction *f = &p->functions[i];
    for (uint32_t j = 0; j < f->length; j++) {
      if (f->code[j].op == ZX_OP_RESOURCE) {
        require01(in, f->code[j].args[1] < p->resource_count, "invalid resource index");
      }
    }
  }
  if (layout) {
    layout->entries = in->at;
  }
  p->root = index01(in, p->module_count);
  p->entry = word(in);
  p->view = word(in);
  uint32_t slots = p->modules[p->root].slots;
  require01(in,
            (p->entry == -1 || (uint32_t)p->entry < slots) &&
                (p->view == -1 || (uint32_t)p->view < slots),
            "invalid entry");
  require01(in, !word(in) && in->at == in->length,
            "unsupported locations or trailing bytes");
  if (layout) {
    layout->end = in->at;
  }
  if (bindings) {
    /* Bind declarations once, including imports that occur only on cold paths. */
    for (uint32_t i = 0; i < import_count; i++) {
#ifndef __ANDROID__
      if (imports[i].android) {
        continue;
      }
#endif
      bindings->visit(bindings->host, r, imports[i].op, imports[i].name);
    }
    for (uint32_t i = 0; i < p->function_count; i++) {
      ZxFunction *f = &p->functions[i];
      if (f->body) {
        /* Undecoded bodies: the header walk yields the full operand count,
           so scanning the wire finds every intrinsic without decoding. */
        Reader scan = {in->data, in->length, f->body};
        uint32_t blocks = vector01(&scan, 12);
        for (uint32_t b = 0; b < blocks; b++) {
          uint32_t params = vector01(&scan, 4);
          scan.at += (size_t)params * 4;
          uint32_t ops = vector01(&scan, 4);
          for (uint32_t k = 0; k < ops; k++) {
            uint32_t op, type, n = instruction_header(&scan, &op, &type);
            if (op == ZX01_INTRINSIC && n >= 2 &&
                zx_image_word(scan.data + scan.at) == ZX_OP_BUILTIN) {
              bindings->visit(bindings->host, r, ZX_OP_BUILTIN,
                              zx_image_word(scan.data + scan.at + 4));
            }
            scan.at += (size_t)n * 4;
          }
        }
        continue;
      }
      for (uint32_t j = 0; j < f->length; j++) {
        if (f->code[j].op == ZX_OP_BUILTIN) {
          bindings->visit(bindings->host, r, f->code[j].op, f->code[j].args[1]);
        }
      }
    }
  }
  if (!lazy) {
    free(imports);
  }
}
