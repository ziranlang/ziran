#ifndef ZIRAN_ZX_HEAP_H
#define ZIRAN_ZX_HEAP_H
#include "runtime.h"
#include <string.h>

/* Values of ZxHeap.builtin that are not builtin function numbers. */
enum { ZX_HEAP_CLOSURE = -1, ZX_HEAP_NATIVE = -2 };

/* Weak index shared by immutable text and Lua byte strings. The hash only
   chooses a candidate. Check the representation, length and full contents
   on every hit. Collection clears all slots before reclaiming strings. */
enum { ZX_SHORT_TEXT_LIMIT = 32 };

static inline ZxHeap **zx_short_text_slot(ZxRuntime *r, const char *bytes,
                                          const uint16_t *units, size_t n) {
  unsigned hash = (unsigned)n;
  if (n) {
    hash = hash * 31 + (bytes ? (unsigned char)bytes[0] : units[0]);
    hash = hash * 31 + (bytes ? (unsigned char)bytes[n / 2] : units[n / 2]);
    hash = hash * 31 + (bytes ? (unsigned char)bytes[n - 1] : units[n - 1]);
  }
  /* Mix the high bits too. Case changes can cancel in the low bits. */
  uint32_t mixed = (uint32_t)hash * UINT32_C(2654435761);
  size_t slots = sizeof r->short_ascii / sizeof *r->short_ascii;
  return &r->short_ascii[((uint64_t)mixed * slots) >> 32];
}

/* A boxed local is stored only in the frame; captures receive a normal cell. */
enum { ZX_BOXED_LOCAL = -1 };

/* Include shared local cells while excluding scalar scratch tags, array
   holes and null. Never interpret the bits of a number as a GC pointer. */
static inline int zx_is_reference(ZxValue v) {
  return v.type == ZX_BOXED_LOCAL || (v.type >= ZX_STRING && v.type != ZX_NULL);
}

static inline ZxValue *zx_frame_register(ZxFrame *frame, uint32_t index) {
  if (index >= frame->nregisters) {
    zx_error("bad register");
  }
  return &frame->registers[index];
}

static inline ZxValue *zx_frame_local_slot(ZxFrame *frame, uint32_t index) {
  if (index >= frame->nlocals) {
    zx_error("bad local");
  }
  return &frame->locals[index];
}

static inline ZxValue *zx_frame_local(ZxFrame *frame, uint32_t index) {
  ZxValue *slot = zx_frame_local_slot(frame, index);
  return slot->type == ZX_BOXED_LOCAL ? slot->heap->items : slot;
}

/* A closure and its cells can outlive the frame that created them. Resolve
   the current cell on every access, including after a debug hook or yield. */
static inline ZxValue *zx_frame_capture(ZxFrame *frame, uint32_t index) {
  ZxHeap *closure = frame->closure.heap;
  if (index >= closure->length || closure->items[index].type != ZX_CELL) {
    zx_error("bad capture");
  }
  return closure->items[index].heap->items;
}

static inline ZxValue *zx_module_slot(ZxRuntime *r, uint32_t module, uint32_t slot) {
  if (module >= r->program.module_count || slot >= r->program.modules[module].slots) {
    zx_error("bad global");
  }
  return &r->program.modules[module].globals[slot];
}

/* These operations occur in the innermost loop of both execution engines.
   Keep ordinary numeric values in registers. Complex operators and coercions
   still use the runtime's shared implementation. */
static inline ZxValue zx_literal_number(uint64_t bits) {
  double number;
  memcpy(&number, &bits, sizeof number);
  return (ZxValue){ZX_NUMBER, .number = number};
}

static inline int zx_condition(ZxValue value) {
  return value.type == ZX_BOOLEAN ? value.number != 0 : zx_truth(value);
}

ZxValue zx_binary_special(ZxRuntime *, unsigned, ZxValue, ZxValue);

static inline ZxValue zx_eval_binary(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b) {
  if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
    double x = a.number, y = b.number;
    switch (op) {
    case 0:
      return (ZxValue){ZX_NUMBER, .number = x + y};
    case 1:
      return (ZxValue){ZX_NUMBER, .number = x - y};
    case 2:
      return (ZxValue){ZX_NUMBER, .number = x * y};
    case 3:
      return (ZxValue){ZX_NUMBER, .number = x / y};
    case 6:
      return (ZxValue){ZX_BOOLEAN, .number = x == y};
    case 7:
      return (ZxValue){ZX_BOOLEAN, .number = x != y};
    case 8:
      return (ZxValue){ZX_BOOLEAN, .number = x < y};
    case 9:
      return (ZxValue){ZX_BOOLEAN, .number = x <= y};
    case 10:
      return (ZxValue){ZX_BOOLEAN, .number = x > y};
    case 11:
      return (ZxValue){ZX_BOOLEAN, .number = x >= y};
    }
  }
  return zx_binary_special(r, op, a, b);
}

/* Generated code checks the same two heap limits at every allocation site.
 * Keep a single copy of that check in compact native builds. */
#ifdef ZIRAN_COMPACT_NATIVE
static __attribute__((noinline, unused)) void zx_heap_safepoint(ZxRuntime *r) {
#else
static inline void zx_heap_safepoint(ZxRuntime *r) {
#endif
  if (r->heap_count > r->next_collection ||
      (r->next_collection_bytes && r->allocation_bytes >= r->next_collection_bytes)) {
    zx_collect(r);
  }
}

static inline uint64_t zx_string_hash(const ZxHeap *string) {
  uint64_t hash = 1469598103934665603ull;
  for (size_t i = 0; i < string->length; i++) {
    hash = (hash ^ string->text[i]) * 1099511628211ull;
  }
  return hash;
}

/* Strings are immutable. Cache low hash bits, never a bucket position, so
   tables, object properties and collections can share the same result. */
static inline uint32_t zx_property_hash(ZxHeap *key) {
  if (!key->property_hash) {
    key->property_hash = (uint32_t)zx_string_hash(key);
  }
  return key->property_hash;
}

/* Temporary argument vectors must survive callbacks, GC and fiber switches. */
typedef struct {
  ZxStackChunk *stack;
  size_t used;
  ZxRoots roots;
} ZxScratch;

static inline ZxValue *zx_scratch_begin(ZxRuntime *r, ZxScratch *scope, size_t n) {
  scope->stack = r->stack;
  scope->used = r->stack ? r->stack->used : 0;
  ZxValue *values = zx_stack_values(r, n);
  scope->roots = (ZxRoots){r->roots, values, n};
  r->roots = &scope->roots;
  return values;
}

static inline void zx_scratch_end(ZxRuntime *r, ZxScratch *scope) {
  r->roots = scope->roots.parent;
  r->stack = scope->stack ? scope->stack : r->stack_base;
  r->stack->used = scope->used;
}

/* Grow an array, Lua table or record while preserving its initialized prefix. */
void zx_reserve_values(ZxRuntime *, ZxHeap *, size_t needed);
void zx_object_clear_index(ZxHeap *);
ZxValue zx_heap_value(ZxRuntime *, int type, size_t length);
ZxValue zx_native_call(ZxRuntime *, ZxValue function, const ZxValue *args,
                       size_t count);
ZxValue zx_native_method_call(ZxRuntime *, ZxValue function, const ZxValue *args,
                              size_t count);
int zx_native_has_receiver(void);
void zx_native_set_receiver(int);
ZxValue zx_userdata_get(ZxRuntime *, ZxValue userdata, ZxValue key);
void zx_natives_mark(ZxRuntime *, void (*mark)(ZxValue));
void zx_natives_dispose(ZxRuntime *);
int zx_native_name(const uint16_t *text, size_t length);
void zx_raise_message(const char *message);
void zx_raise_runtime(ZxRuntime *);

/* A signature whose every parameter accepts any value (tag 255) needs no
   argument checks: the shared untyped entry below then builds exactly the
   frame zx_native_frame would, without its parameter loop or the by-value
   frame copy. Growth, overflow and argument-count failures still take the
   checked entry from inside the untyped path. */
static inline int zx_untyped_signature(const ZxFunction *f) {
  for (uint32_t i = 0; i < f->arity; i++) {
    if (f->parameters[i] != 255) {
      return 0;
    }
  }
  return 1;
}

/* A verified untyped signature needs no parameter checks. The compiler passes
   its compact register count here, while direct execution uses the full set.
   A frame that needs a new chunk or a diagnostic goes through the checked
   entry point before changing the current stack or call depth. */
static inline void zx_enter_untyped(ZxRuntime *r, ZxFrame *frame, ZxValue closure,
                                    const ZxValue *args, size_t argc,
                                    uint32_t registers, uint32_t locals,
                                    uint32_t arity) {
  ZxStackChunk *stack = r->stack;
  size_t slots = (size_t)registers + locals;
  if (!stack || slots > stack->capacity - stack->used || r->depth >= 512 ||
      argc < arity) {
    *frame = zx_native_frame(r, closure, args, argc, registers);
    return;
  }
  r->depth++;
  zx_raise_runtime(r);
  ZxValue *values = stack->values + stack->used;
  *frame = (ZxFrame){.parent = r->frame,
                     .closure = closure,
                     .registers = values,
                     .locals = values + registers,
                     .nregisters = registers,
                     .nlocals = locals,
                     .stack = stack,
                     .stack_used = stack->used};
  stack->used += slots;
  if (arity) {
    memcpy(frame->locals, args, arity * sizeof *args);
    memset(values, 0, registers * sizeof *values);
    memset(frame->locals + arity, 0, (locals - arity) * sizeof *values);
  } else {
    memset(values, 0, slots * sizeof *values);
  }
  zx_debug_enter(r, frame, &r->program.functions[closure.heap->function]);
}

void zx_report_error(const char *message);
size_t zx_location(ZxRuntime *, unsigned level, char *out, size_t size);
/* The stderr traceback after a report's message line. */
void zx_report_traceback(ZxRuntime *);

/* The Lua bridge owns call conventions, string identity, result packs and
   handler dispatch. The neutral error paths name only these entry points;
   the bridge library defines them. */
ZxValue zx_bridge_call(ZxRuntime *, ZxValue fn, const ZxValue *, size_t);
ZxValue zx_bridge_string(ZxRuntime *, const char *, size_t);
ZxValue zx_protect_dispatch(ZxRuntime *, ZxValue handler, ZxValue *error);

/* The frame LEVEL Lua-source levels above the running frame: bridge frames
   and running natives fold into the call that carries them. Returns NULL
   past the top or when the chain holds no Lua-source frames at all. */
ZxFrame *zx_lua_level_frame(ZxRuntime *, unsigned level);
ZxFrame *zx_lua_frame_above(ZxRuntime *, ZxFrame *top, unsigned level);
int zx_lua_frame_chain(ZxRuntime *);
void zx_throw_bridge(ZxRuntime *, ZxValue);
void zx_table_release(ZxHeap *);
void zx_table_mark(ZxHeap *, void (*mark)(ZxValue), ZxHeap **weak);
void zx_table_clear_weak(ZxHeap *weak);

void zx_async_mark(ZxRuntime *, void (*mark)(ZxValue));
size_t zx_encode_utf8(const ZxHeap *string, char *out);
#endif
