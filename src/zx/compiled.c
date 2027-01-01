/* Fixed runtime for LLVM bodies. The only values crossing the IR boundary are
   pointers and 32-bit integers. The target C compiler owns the closure ABI. */
#include "heap.h"
#include "guarded.h"
#include "host_call.h"
#include "native_abi.h"
#include "opcodes.h"
#include "typed.h"
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#ifdef ZIRAN_GUEST_LLVM
#include "guest.h"
#endif
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
#include "execution_profile.h"
#if defined(ZIRAN_AOT) && defined(__linux__) && defined(__ELF__) && defined(__GNUC__)
/* The Linux runner exports this slot from the main executable. Its offset
   is fixed before program.so loads, so checking for a profile on every call
   needs no dynamic TLS lookup. The sidecar defines no new static TLS. */
extern _Thread_local ZxExecutionProfile *zx_execution_profile
    __attribute__((tls_model("initial-exec")));
#endif
#endif

typedef struct {
  ZxNativeContext native;
  ZxRuntime *runtime;
  const ZxValue *arguments;
  size_t length;
  uint64_t declined, final_iterations;
  uint8_t misses;
  void *span;
#ifdef ZIRAN_GUEST_LLVM
  ZxGuest *guest;
  uint32_t guest_owner;
#endif
} Invocation;

typedef uint32_t (*Body)(Invocation *, ZxValue *, const ZxValue *, ZxValue *, uint32_t);
extern Body const zx_bodies[];
extern const uint32_t zx_body_count;
/* Bodies that only use their arguments and one result slot. */
extern const uint8_t zx_frameless[];

/* Functions that a method of arrays calls for each item, without a frame. */
typedef struct {
  uint32_t id;
  ZxLeaf call;
} Leaf;

extern const Leaf zx_leaves[];
extern const uint32_t zx_leaf_count;
extern const char zx_image_digest[];

/* Registers and locals of each body, so that entering one does not decode its function.
   Objects made before this table do not have it. */
typedef struct {
  uint32_t registers, locals;
} FrameSize;

#if defined(__ELF__) && defined(__GNUC__) && !defined(ZIRAN_GUEST_LLVM) &&             \
    !defined(ZX_LIVE_CODE)
extern const FrameSize zx_frame_sizes[] __attribute__((weak, visibility("hidden")));
#define KNOWN_FRAME_SIZES (zx_frame_sizes != NULL)
#else
static const FrameSize zx_frame_sizes[1];
#define KNOWN_FRAME_SIZES 0
#endif

/* The decoded graph is immutable for the lifetime of a call. Arguments for
   each operation are constants in the object, including debug scopes. */
#define frame (ctx->native.frame)
#define args (ctx->arguments)
#define argc (ctx->length)
#define R(i) (*zx_frame_register(&frame, (i)))
#define S(i)                                                                           \
  ((i) < r->program.string_count ? r->program.strings[(i)]                             \
                                 : (zx_error("bad string reference"), zx_void()))
#define ZX_COUNT(name) name##_count
#define ZX_VALUES(name, read, first, step)                                             \
  size_t ZX_COUNT(name) = count > (first) ? 1 + (count - 1 - (first)) / (step) : 0;    \
  ZxValue name[ZX_COUNT(name) ? ZX_COUNT(name) : 1];                                   \
  for (size_t i = 0; i < ZX_COUNT(name); i++)                                          \
  name[i] = read(a[(first) + i * (step)])

/* These operations only copy rooted values or update source metadata. As
   with native register moves, they cannot grow the heap or call user code.
   Keep polls on every other helper, call entry and loop backedge. */
static inline int needs_poll(unsigned op) {
  return op != ZX_OP_LINE && op != ZX_OP_STRING && op != ZX_OP_GLOBAL_GET &&
         op != ZX_OP_CAPTURE_GET;
}

#define ZX_COMPILED_OPS
#define ZX_INSTRUCTION(name, number, operands, ...)                                    \
  void zx_op_##name(Invocation *ctx, const uint32_t *a, uint32_t count) {              \
    ZX_ONLY_OPERATION(number);                                                         \
    ZxRuntime *r = ctx->runtime;                                                       \
    ZxValue closure = frame.closure;                                                   \
    (void)closure;                                                                     \
    (void)a;                                                                           \
    (void)count;                                                                       \
    if (needs_poll(ZX_OP_##name)) {                                                    \
      zx_heap_safepoint(r);                                                            \
    }                                                                                  \
    __VA_ARGS__                                                                        \
  }
#include "instructions.def"
#undef ZX_INSTRUCTION
#undef ZX_COMPILED_OPS
#undef ZX_VALUES
#undef ZX_COUNT

/* A spread of a fresh, otherwise unused rest pack needs only the final
   array. Do not expose a pack marker or reuse the shared empty pack. */
void zx_ir_rest_array(Invocation *ctx, uint32_t dst, uint32_t from) {
  ZxRuntime *r = ctx->runtime;
  zx_heap_safepoint(r);
  size_t n = from < argc ? argc - from : 0;
  ZxValue result = zx_array(r, n ? args + from : NULL, n);
  /* An absent element from an applied array becomes a present undefined. */
  for (size_t i = 0; i < n; ++i) {
    if (result.heap->items[i].type == ZX_VOID) {
      result.heap->items[i] = zx_void();
    }
  }
  R(dst) = result;
}

/* Only an attached Uint8Array with an existing numeric element can lend a
   writable byte. Resolve the live view (including its offset and length) before
   the destination write, which can alias either input. */
const unsigned char *zx_ir_byte_get(Invocation *ctx, const uint32_t *a) {
  ZxValue key = R(a[2]);
  ZxTraceBytes view = {0};
  double value;
  if (key.type == ZX_NUMBER && key.number <= UINT32_MAX &&
      zx_trace_borrow_bytes(R(a[1]), &view) &&
      zx_trace_read_byte(&view, key.number, &value)) {
    R(a[0]) = (ZxValue){.type = ZX_NUMBER, .number = value};
    return view.data + (uint32_t)key.number;
  }
  zx_op_GET(ctx, a, 3);
  return NULL;
}

#undef R
#undef S
#undef frame
#undef args
#undef argc

int zx_ir_truth(Invocation *ctx, uint32_t slot) {
  return zx_condition(*zx_frame_register(&ctx->native.frame, slot));
}

void zx_ir_poll(Invocation *ctx) {
  zx_heap_safepoint(ctx->runtime);
}

#ifdef ZIRAN_NATIVE_COUNTS
static uint64_t *counts;
#endif

static inline void count_frameless(ZxRuntime *r, uint32_t id) {
  (void)r;
  (void)id;
#ifdef ZIRAN_NATIVE_COUNTS
  __atomic_fetch_add(&counts[id], UINT64_C(1), __ATOMIC_RELAXED);
#endif
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
  if (zx_execution_profile) {
    zx_count_entry(r, id, 1);
  }
#endif
}

/* How many calls typed native bodies may nest from here. They share the
   executor's limit but count only among themselves: each call may take 1 KiB of
   the stack. They never allocate or call user code, so they need no frame or
   safepoint. */
uint32_t zx_ir_typed_calls(Invocation *ctx) {
  ZxRuntime *r = ctx->runtime;
  if (r->depth >= ZX_CALL_DEPTH || (!zx_stack_fits(r, ctx) && !zx_stack_measure(r))) {
    return 0;
  }
  uintptr_t left = ((uintptr_t)ctx - r->stack_floor) >> 10;
  uint32_t calls = ZX_CALL_DEPTH - r->depth;
  return left < calls ? (uint32_t)left : calls;
}

/* Compiled loads and stores carry no range check. On a guarded host their
   addresses stay inside the reservation, so make it before the first one. */
ZxMemory *zx_ir_typed_memory(Invocation *ctx) {
  ZxMemory *memory = &ctx->runtime->memory;
#ifdef ZX_MEMORY_GUARDED
  if (!memory->base && !zx_memory_reserve(memory)) {
    zx_error("cannot reserve the address space of program memory");
  }
#endif
  if (!memory->globals) {
    const ZxProgram *p = &ctx->runtime->program;
    memory->globals = malloc((p->module_count + 1) * sizeof *memory->globals);
    if (!memory->globals) {
      zx_error("out of memory");
    }
    for (uint32_t i = 0; i < p->module_count; i++) {
      memory->globals[i] = p->modules[i].globals;
    }
  }
  return memory;
}

/* A managed native caller enters a typed body without a frame. */
ZxMemory *zx_ir_typed_enter(Invocation *ctx, uint32_t id) {
  count_frameless(ctx->runtime, id);
  return zx_ir_typed_memory(ctx);
}

/* The ordinary call, for arguments that the direct one does not take. */
void zx_ir_call_checked(Invocation *ctx, ZxValue *result, uint32_t id,
                        const ZxValue *arguments, uint32_t count) {
  ZxRuntime *r = ctx->runtime;
  *result = zx_call_values(r, zx_direct_closure(r, id), arguments, count);
}

uint32_t zx_ir_memory(ZxMemory *m, uint32_t op, uint32_t a, uint32_t b, uint32_t c) {
  return zx_memory_operation(m, op, a, b, c);
}

void zx_ir_memory_copy(ZxMemory *m, uint32_t to, uint32_t from, uint32_t bytes) {
  zx_memory_copy(m, to, from, bytes);
}

uint32_t zx_ir_typed_i32(const ZxValue *arguments, uint32_t index) {
  return (uint32_t)zx_i32_argument(arguments[index]).number;
}

uint64_t zx_ir_typed_i64(const ZxValue *arguments, uint32_t index) {
  return zx_typed_argument(ZX01_I64, arguments[index]).word;
}

static uint32_t scalar_type(const ZxFunction *f, uint32_t i) {
  if (f->signature) {
    return f->signature[i];
  }
  unsigned char tag = i < f->arity ? f->parameters[i] : f->result;
  return tag == (unsigned char)ZX_NUMBER    ? ZX01_F64
         : tag == (unsigned char)ZX_BOOLEAN ? ZX01_BOOL
                                            : ZX01_VOID;
}

/* A typed body calls a native function, or the function value at an address, see
   host_call.h. The frame of the caller keeps them and the arguments alive. */
static uint64_t call_host(ZxRuntime *r, uint32_t call, uint32_t caller, uint32_t line,
                          va_list words) {
  ZxValue values[1 + ZX_HOST_ARGUMENTS];
  uint32_t target = (uint32_t)va_arg(words, uint64_t), count = 0;
  for (uint32_t types = (call & ~ZX_HOST_CALL) >> ZX_HOST_TYPES; types; types >>= 3) {
    values[++count] = zx_typed_value(types & 7, va_arg(words, uint64_t));
  }
  zx_heap_safepoint(r);
  ZxFrame frame = {.parent = r->frame,
                   .closure = zx_direct_closure(r, caller),
                   .registers = values,
                   .nregisters = count + 1,
                   .line = line};
  values[0] = zx_void();
  r->frame = &frame;
  values[0] = call & ZX_HOST_NATIVE ? zx_native_named(r, target)
                                    : zx_typed_load_at(r, ZX_LOAD_VALUE, target);
  ZxValue result = zx_call_values(r, values[0], values + 1, count);
  uint32_t wants = call & 3, type = wants == ZX_HOST_UNBOX_BOOL ? ZX01_BOOL : ZX01_F64;
  if (wants == ZX_HOST_NUMBER) {
    values[0] = result;
    result = zx_unary(r, 2, result);
  } else if (wants && !zx_unbox_matches(type, result)) {
    zx_report_unbox(r, &frame, NULL, 0, type, 0, result);
  }
  r->frame = frame.parent;
  return wants ? zx_typed_bits(type, result) : 0;
}

/* A typed body calls a function that has none. Arguments and result are the 64-bit
   words of its portable types. The caller gets a frame for as long as this takes, so
   errors name it and its line. */
uint64_t zx_ir_typed_call(ZxMemory *memory, uint32_t id, uint32_t caller, uint32_t line,
                          ...) {
  ZxRuntime *r = (ZxRuntime *)(void *)((char *)memory - offsetof(ZxRuntime, memory));
  va_list words;
  va_start(words, line);
  if (id & ZX_HOST_CALL) {
    uint64_t result = call_host(r, id, caller, line, words);
    va_end(words);
    return result;
  }
  const ZxFunction *f = &r->program.functions[id];
  ZxValue arguments[64];
  for (uint32_t i = 0; i < f->arity; i++) {
    arguments[i] = zx_typed_value(scalar_type(f, i), va_arg(words, uint64_t));
  }
  va_end(words);
  ZxFrame frame = {
      .parent = r->frame, .closure = zx_direct_closure(r, caller), .line = line};
  r->frame = &frame;
  ZxValue value = zx_call_direct(r, id, arguments, f->arity);
  r->frame = frame.parent;
  uint32_t type = scalar_type(f, f->arity);
  return type == ZX01_VOID ? 0 : zx_typed_bits(type, value);
}

/* The same errors as the executor's typed operations, reported at the
   failing source line of the function that raised them. */
static void typed_trap(ZxMemory *memory, uint32_t code, uint32_t line, uint32_t id,
                       int direct) {
  static const char *const messages[] = {"i32 division by zero", "i64 division by zero",
                                         "out of range i32 conversion",
                                         "out of range integer conversion"};
  ZxRuntime *r = (ZxRuntime *)(void *)((char *)memory - offsetof(ZxRuntime, memory));
  /* A native caller enters the body without a frame, so give it one here. */
  ZxFrame frame = {.parent = r->frame};
  if (id < r->program.function_count &&
      (direct || !(r->frame && r->frame->closure.type == ZX_FUNCTION &&
                   r->frame->closure.heap->builtin == ZX_HEAP_CLOSURE &&
                   r->frame->closure.heap->function == id))) {
    frame.closure = zx_direct_closure(r, id);
    r->frame = &frame;
  }
  if (line && r->frame) {
    r->frame->line = line;
  }
  if (!code || code > 4) {
    r->depth++;
    zx_depth_error(r);
  }
  zx_error("%s", messages[code - 1]);
}

void zx_ir_typed_trap(ZxMemory *memory, uint32_t code, uint32_t line, uint32_t id) {
  typed_trap(memory, code, line, id, 0);
}

/* Layout shared with typed_site in the LLVM emitter. Only the error path
   needs closures for the native scalar callers. */
typedef struct TypedSite {
  const struct TypedSite *parent;
  uint32_t id, line;
} TypedSite;

void zx_ir_typed_failure(ZxMemory *memory, const TypedSite *site, uint32_t code,
                         uint32_t line, uint32_t id) {
  ZxRuntime *r = (ZxRuntime *)(void *)((char *)memory - offsetof(ZxRuntime, memory));
  ZxFrame callers[ZX_TRACE_FRAMES] = {0};
  ZxFrame **next = &r->frame, *parent = r->frame;
  int direct = site != NULL;
  for (unsigned i = 0; site && i < ZX_TRACE_FRAMES; i++, site = site->parent) {
    if (site->id >= r->program.function_count) {
      break;
    }
    callers[i].closure = zx_direct_closure(r, site->id);
    callers[i].line = site->line;
    callers[i].parent = parent;
    *next = &callers[i];
    next = &callers[i].parent;
  }
  typed_trap(memory, code, line, id, direct);
}

enum { BATCH_TURNS = 32 };

/* The frame uses the graph's original slots, so the runtime's checked loop
   batches can consume them directly. Recheck a declined site periodically. */
void zx_ir_backedge(Invocation *ctx, uint32_t top, uint32_t tail) {
  uint64_t bit = UINT64_C(1) << (tail & 63);
  zx_ir_poll(ctx);
  uint32_t id = ctx->native.frame.closure.heap->function;
  if (ctx->runtime->program.functions[id].body) {
    /* Batches read the decoded loop. A short one is over before that pays. */
    if (++ctx->misses < BATCH_TURNS) {
      return;
    }
    ctx->misses = 0;
    zx_lazy_function(ctx->runtime, id);
  }
  /* A batch that leaves its final iteration to the body needs no new plan
     on the following jump. A collision just skips one optimization. */
  if (ctx->final_iterations & bit) {
    ctx->final_iterations &= ~bit;
  } else if (ctx->declined & bit) {
    if (++ctx->misses == 0) {
      ctx->declined = 0;
    }
  } else {
    int batch =
        zx_native_trace(ctx->runtime, &ctx->native.frame, top, tail, NULL, NULL);
    if (!batch) {
      ctx->declined |= bit;
    } else if (batch == ZX_TRACE_REPLAY) {
      ctx->final_iterations |= bit;
    }
  }
}

/* The result type a closure declares, or -1 for any other value. */
int zx_ir_result_type(Invocation *ctx, const ZxValue *value) {
  if (value->type != ZX_FUNCTION || value->heap->builtin != ZX_HEAP_CLOSURE) {
    return -1;
  }
  return ctx->runtime->program.functions[value->heap->function].result;
}

static ZxValue enter(ZxRuntime *, ZxValue, const ZxValue *, size_t);

#if defined(__x86_64__) && defined(__ELF__) && defined(__GNUC__) &&                    \
    !defined(ZX_RESUMABLE)
#define ZX_GUARDED_ENTRY 1
static ZxValue enter_guarded(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue enter_any(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static int try_guarded(uint32_t, const ZxValue *, uint32_t, ZxValue *);
#endif

/* Whether a frameless body can take these arguments as they are. */
static inline int takes_arguments(const ZxFunction *fn, const ZxValue *arguments,
                                  size_t count) {
  if (count < fn->arity) {
    return 0;
  }
  for (uint32_t i = 0; i < fn->arity; i++) {
    if (fn->parameters[i] != 255 && arguments[i].type != fn->parameters[i]) {
      return 0;
    }
  }
  return 1;
}

/* Enters a synchronous closure with all its arguments, without the checks for the
   other callable kinds. Returns 0 when the ordinary call has to do it. */
static inline int call_closure(Invocation *ctx, ZxValue *result, const ZxValue *callee,
                               const ZxValue *arguments, uint32_t count) {
  ZxRuntime *r = ctx->runtime;
  uint32_t id = callee->heap->function;
  ZxFunction *fn = &r->program.functions[id];
  if (!fn->native || fn->result == ZX_RESULT_ASYNC || count < fn->arity) {
    return 0;
  }
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
  if (zx_execution_profile) {
    return 0;
  }
#endif
#ifdef ZX_GUARDED_ENTRY
  /* The caller already polled and checked arity and profiling. A body with a
   * known frame size can return directly into the caller's slot. On a miss, enter
   * the managed frame once without repeating the private attempt. */
  if (fn->native == enter_guarded && (KNOWN_FRAME_SIZES || !fn->body) &&
      r->depth < ZX_CALL_DEPTH && zx_stack_fits(r, &id) && zx_stack_spare(r, 2048)) {
    if (try_guarded(id, arguments, count, result)) {
      count_frameless(r, id);
    } else {
      *result = enter_any(r, *callee, arguments, count);
    }
    return 1;
  }
#endif
  if (fn->native != enter) {
    if (fn->native == zx_interpret) {
      return 0;
    }
    *result = fn->native(r, *callee, arguments, count);
#ifdef ZX_GUARDED_ENTRY
  } else if (zx_frameless[id] == 2) {
    /* x86_object marks private bodies accepting any argument tags.
     * Only their return writes the result, after the last input read.
     * Matching enter above also excludes a replacement from another image. */
    count_frameless(r, id);
    zx_bodies[id](ctx, result, arguments, NULL, count);
#endif
  } else if (zx_frameless[id] && takes_arguments(fn, arguments, count)) {
    ZxValue value;
    count_frameless(r, id);
    zx_bodies[id](ctx, &value, arguments, NULL, count);
    *result = value;
  } else {
    *result = enter(r, *callee, arguments, count);
  }
  return 1;
}

#ifdef ZX_RESUMABLE
#define call_wrapped(...) 0 /* A suspended call goes on through its wrapper. */
#else
enum { WRAPPED_ARGUMENTS = 8 };

/* Calls the closure of a public function without its wrapper in between. That puts
   the receiver before the named arguments and the others in an array after them.
   Returns 0 when the ordinary call has to do it. */
static int call_wrapped(Invocation *ctx, ZxValue *result, const ZxValue *callee,
                        const ZxValue *receiver, const ZxValue *arguments,
                        uint32_t count) {
  ZxRuntime *r = ctx->runtime;
  const ZxValue *saved = zx_wrapped_function(r, *callee);
  if (!saved) {
    return 0;
  }
  const ZxFunction *fn = &r->program.functions[saved[0].heap->function];
  uint32_t arity = fn->arity, first = zx_truth(saved[1]);
  uint32_t last = arity - zx_truth(saved[2]);
  ZxValue values[WRAPPED_ARGUMENTS];
  ZxRoots roots = {r->roots, values, arity};
  if (!fn->native || fn->result == ZX_RESULT_ASYNC || (first && saved[1].number >= 2)) {
    return 0;
  }
  int reordered = first || last < arity || count < arity;
  if (reordered) {
    if (arity > WRAPPED_ARGUMENTS) {
      return 0;
    }
    if (first) {
      values[0] = receiver ? zx_read_value(receiver) : zx_void();
    }
    uint32_t fixed = last - first, provided = fixed < count ? fixed : count;
    for (uint32_t i = 0; i < provided; i++) {
      values[first + i] = zx_read_value(arguments + i);
    }
    for (uint32_t i = first + provided; i < arity; i++) {
      values[i] = zx_void();
    }
    r->roots = &roots;
    if (last < arity) {
      uint32_t skip =
          saved[2].type == ZX_NUMBER && saved[2].number == ZX_WRAP_REST ? provided : 0;
      values[last] = zx_array(r, count > skip ? arguments + skip : NULL, count - skip);
    }
    arguments = values;
  }
  /* The wrapper is a native on the caller's frame, see invoke_native. */
  ZxFrame *caller = r->frame;
  if (caller) {
    caller->native++;
  }
  ZxValue closure = saved[0];
  if (!call_closure(ctx, result, &closure, arguments, arity)) {
    *result = zx_call_values(r, closure, arguments, arity);
  }
  if (caller) {
    caller->native--;
  }
  if (reordered) {
    r->roots = roots.parent;
  }
  return 1;
}

#endif

/* A call with its arguments already in order. The caller's registers keep
   the callee and the arguments alive until it returns. */
void zx_ir_call(Invocation *ctx, ZxValue *result, const ZxValue *callee,
                const ZxValue *arguments, uint32_t count) {
  ZxRuntime *r = ctx->runtime;
  zx_heap_safepoint(r);
  if (callee->type == ZX_FUNCTION &&
      (callee->heap->builtin == ZX_HEAP_CLOSURE
           ? call_closure(ctx, result, callee, arguments, count)
           : callee->heap->builtin == ZX_HEAP_NATIVE &&
                 call_wrapped(ctx, result, callee, NULL, arguments, count))) {
    return;
  }
  *result = zx_call_values(r, *callee, arguments, count);
}

#include "compiled_access.h"

void zx_ir_call_this(Invocation *ctx, ZxValue *result, const ZxValue *callee,
                     const ZxValue *receiver, const ZxValue *arguments,
                     uint32_t count) {
  zx_heap_safepoint(ctx->runtime);
  if (callee->type == ZX_FUNCTION && callee->heap->builtin == ZX_HEAP_NATIVE &&
      call_wrapped(ctx, result, callee, receiver, arguments, count)) {
    return;
  }
  *result = zx_call_this(ctx->runtime, *callee, *receiver, arguments, count);
}

void zx_ir_missing_return(void) {
  zx_error("function has no return");
}

#ifdef ZIRAN_NATIVE_COUNTS
static FILE *destination;

static void finish_counts(void) {
  fprintf(destination,
          "# ziran-native-counts-v1\n# image-sha256\t%s\nfunction_id\tentries\n",
          zx_image_digest);
  for (uint32_t i = 0; i < zx_body_count; i++) {
    fprintf(destination, "%u\t%llu\n", i,
            (unsigned long long)__atomic_load_n(&counts[i], __ATOMIC_RELAXED));
  }
  if (ferror(destination) || fclose(destination)) {
    fputs("ziran: cannot finish native counts output\n", stderr);
    _Exit(EXIT_FAILURE);
  }
}

static void prepare_counts(void) {
  if (counts) {
    return;
  }
  const char *path = getenv("ZIRAN_NATIVE_COUNTS_FILE");
  if (!path || !*path) {
    zx_error("counting builds require ZIRAN_NATIVE_COUNTS_FILE");
  }
  destination = fopen(path, "w");
  counts = calloc(zx_body_count, sizeof *counts);
  if (!counts || !destination || atexit(finish_counts)) {
    zx_error("cannot prepare native counts output");
  }
}
#endif

/* LLVM allocates this opaque context with target C alignment. It never guesses
 * a host struct layout or uses the C aggregate-return ABI for Values. */
const uint32_t zx_ir_context_size = sizeof(Invocation);

static int collection_due(const ZxRuntime *r) {
  return r->heap_count > r->next_collection ||
         (r->next_collection_bytes && r->allocation_bytes >= r->next_collection_bytes);
}

/* A run of code units for a path without a frame. It refuses other operands,
 * so the original call reports them. It also refuses when a collection is due:
 * a path has no safepoint, so its loops would allocate without limit. */
int zx_ir_units(Invocation *ctx, ZxValue *out, const ZxValue *text, const ZxValue *from,
                const ZxValue *count) {
  if (text->type != ZX_STRING || from->type != ZX_NUMBER || count->type != ZX_NUMBER ||
      collection_due(ctx->runtime)) {
    return 0;
  }
  *out = zx_string_units(ctx->runtime, *text, from->number, count->number);
  return 1;
}

/* The part of BASE that slice or substring takes, by BIT, while the method is the
 * runner's own. Refuses what the method itself has to do; see zx_ir_units. */
int zx_ir_text_part(Invocation *ctx, ZxValue *out, const ZxValue *base,
                    const ZxValue *from, const ZxValue *to, uint32_t bit) {
  return !collection_due(ctx->runtime) &&
         zx_text_cut(ctx->runtime, out, base, from, to, bit);
}

/* A search in a text. It refuses where the method can be another one. */
int zx_ir_text_search(Invocation *ctx, ZxValue *out, const ZxValue *text,
                      const ZxValue *part, const ZxValue *at, uint32_t search) {
  return zx_text_search(ctx->runtime, search, out, text, part, at);
}

/* An operation of a Map or Set. It refuses where the method can be another one. */
int zx_ir_table(Invocation *ctx, ZxValue *out, const ZxValue *table, const ZxValue *key,
                const ZxValue *value, uint32_t operation) {
  return zx_table_call(ctx->runtime, operation, out, table, key, value, NULL);
}

/* The function of an operation of a Map or Set, under the same condition. */
int zx_ir_table_method(Invocation *ctx, ZxValue *out, const ZxValue *table,
                       uint32_t operation) {
  ZxHeap *method = zx_table_method(ctx->runtime, operation, table);
  if (method) {
    *out = (ZxValue){.type = ZX_FUNCTION, .heap = method};
  }
  return method != NULL;
}

/* The operation itself while CALLEE is that function. */
int zx_ir_table_apply(Invocation *ctx, ZxValue *out, const ZxValue *callee,
                      const ZxValue *table, const ZxValue *key, const ZxValue *value,
                      uint32_t operation) {
  return zx_table_call(ctx->runtime, operation, out, table, key, value, callee);
}

/* BASE and COUNT more texts or numbers as one text, while concat is the runner's own.
 * It refuses as zx_ir_units does. */
int zx_ir_text_concat(Invocation *ctx, ZxValue *out, const ZxValue *base,
                      const ZxValue *registers, const uint32_t *words, uint32_t count) {
  return !collection_due(ctx->runtime) &&
         zx_text_concat(ctx->runtime, out, zx_value_at(base), registers, words, count);
}

/* The order of two texts by their units. */
int zx_ir_text_order(const ZxValue *left, const ZxValue *right) {
  return zx_string_order(*left, *right);
}

/* The text of a number. It refuses as zx_ir_units does. */
int zx_ir_number_text(Invocation *ctx, const ZxValue *number, ZxValue *out) {
  if (number->type != ZX_NUMBER || collection_due(ctx->runtime)) {
    return 0;
  }
  *out = zx_text(ctx->runtime, *number);
  return 1;
}

/* The number of a text of at most 15 digits and nothing else. */
int zx_ir_digits(const ZxValue *text, ZxValue *out) {
  if (text->type != ZX_STRING) {
    return 0;
  }
  const uint16_t *units = text->heap->text;
  size_t length = text->heap->length;
  uint64_t number = 0;
  if (length - 1 >= 15) {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    unsigned digit = units[i] - (unsigned)'0';
    if (digit > 9) {
      return 0;
    }
    number = number * 10 + digit;
  }
  *out = zx_number((double)number);
  return 1;
}

/* TEXT if a longer text can share its buffer, else NULL. */
static ZxHeap *text_room(ZxHeap *text) {
  const ZxTextRoom *room = text->room;
  return room && room->owner && text->text + text->length == room->units + room->end
             ? text
             : NULL;
}

/* Extends a text in place, for a caller that knows that nothing else can see it. */
static int text_extend(ZxHeap *text, const ZxHeap *more) {
  ZxTextRoom *room = text->room;
  size_t added = more->length;
  if (!text_room(text) || added > room->capacity - room->end ||
      text->builtin != more->builtin) {
    return 0;
  }
  memcpy(text->text + text->length, more->text, added * sizeof *text->text);
  room->end += added;
  text->length += added;
  text->property_hash = 0;
  return 1;
}

/* Apart, so that adding one unit needs no stack. */
static __attribute__((noinline)) int
text_append(ZxHeap *own, const ZxValue *left, const ZxValue *right, ZxValue *result) {
  return right->type == ZX_STRING && text_extend(own, right->heap) &&
         (*result = zx_value_at(left), 1);
}

/* A step of a loop that builds a text: extends OWN in place, the text of LEFT that an
 * earlier step made and nothing else can have seen, if RIGHT fits. */
int zx_ir_text_append(ZxHeap *own, const ZxValue *left, const ZxValue *right,
                      ZxValue *result) {
  if (!own || own != left->heap) {
    return 0;
  }
  ZxTextRoom *room = own->room;
  if (right->type != ZX_STRING || right->heap->length != 1 || !text_room(own) ||
      room->end == room->capacity || own->builtin != right->heap->builtin) {
    return text_append(own, left, right, result);
  }
  room->units[room->end++] = right->heap->text[0];
  own->length++;
  own->property_hash = 0;
  *result = zx_value_at(left);
  return 1;
}

/* The text of RESULT if adding RIGHT to LEFT made it with room for more, else NULL. */
ZxHeap *zx_ir_text_made(const ZxValue *left, const ZxValue *right,
                        const ZxValue *result) {
  return left->type == ZX_STRING && left->heap->length && result->type == ZX_STRING &&
                 result->heap != left->heap &&
                 (right->type != ZX_STRING || result->heap != right->heap)
             ? text_room(result->heap)
             : NULL;
}

/* Admission for a call that runs without a frame. No runtime state can be
 * observed inside it. HEIGHT counts it and the calls it makes the same way, so
 * the depth limit holds as if each had a frame. Depth errors, collection debt
 * and profiling keep the managed entry. The CALL safepoint has already run,
 * with the closure and arguments rooted in parent.
 * Successful admission records exactly one entry using the original ID. */
int zx_ir_scalar_leaf(Invocation *parent, uint32_t id, uint32_t height) {
  ZxRuntime *r = parent->runtime;
  (void)id; /* Only profiling and guest builds count entries. */
  if (r->depth + height > ZX_CALL_DEPTH || collection_due(r)) {
    return 0;
  }
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
  if (zx_execution_profile) {
    return 0;
  }
#endif
#ifdef ZIRAN_GUEST_LLVM
  if (parent->guest) {
    zx_guest_compiled_hit(parent->guest, parent->guest_owner, id);
  }
#endif
#ifdef ZIRAN_NATIVE_COUNTS
  __atomic_fetch_add(&counts[id], UINT64_C(1), __ATOMIC_RELAXED);
#endif
  return 1;
}

/* The function that the method NAME of a class's instance runs, its receiver first, or
 * NULL where only the ordinary call can tell. The first call of a name remembers it. */
const ZxHeap *zx_ir_method(ZxNativeContext *ctx, uint32_t type, uint64_t payload,
                           ZxHeap *name) {
  if (type != ZX_OBJECT) {
    return NULL;
  }
  ZxValue record = {.type = ZX_OBJECT, .heap = (ZxHeap *)(uintptr_t)payload};
  ZxValue body =
      zx_known_method(ctx->runtime, record, (ZxValue){.type = ZX_STRING, .heap = name});
  return body.type == ZX_FUNCTION && body.heap->builtin == ZX_HEAP_CLOSURE ? body.heap
                                                                           : NULL;
}

/* A new value of SHAPE for a small function of native code, which writes what it holds
   at once. NULL when a collection is due first, or when a field may not simply be
   added. Remembered as shape SLOT. */
const ZxHeap *zx_ir_made(ZxNativeContext *ctx, uint32_t shape, const uint32_t *names,
                         uint32_t function, uint32_t slot) {
  return collection_due(ctx->runtime)
             ? NULL
             : zx_new_value(ctx->runtime, shape, names, function, slot);
}

/* See zx_list_room(). NULL too when a collection is due. */
ZxValue *zx_ir_room(Invocation *ctx, ZxHeap *list, ZxHeap *name, uint32_t bit) {
  return collection_due(ctx->runtime) ? NULL
                                      : zx_list_room(ctx->runtime, list, name, bit);
}

/* Set the fields a body reads besides its frame. Each entry writes the frame
   whole, so zero-initializing the complete invocation on every call, frame
   included, only adds a block clear to the call path. */
static inline void invocation_start(Invocation *ctx, ZxRuntime *r,
                                    const ZxValue *arguments, size_t length) {
  ctx->native.strings = r->program.strings;
  ctx->native.modules = r->program.modules;
  ctx->native.texts = &r->texts;
  ctx->native.runtime = r;
  ctx->runtime = r;
  ctx->arguments = arguments;
  ctx->length = length;
  ctx->declined = 0;
  ctx->final_iterations = 0;
  ctx->misses = 0;
  ctx->span = NULL;
#ifdef ZIRAN_GUEST_LLVM
  ctx->guest = NULL;
  ctx->guest_owner = 0;
#endif
}

/* The frame size of a compiled body. Without a table a resident image reads it from
   the checked body, which it decodes on the first call. Only native guest
   code runs on several threads; elsewhere a plain read avoids a barrier on
   every direct call. */
static FrameSize entered_size(ZxRuntime *r, uint32_t id) {
  if (KNOWN_FRAME_SIZES && zx_frame_sizes[id].registers) {
    return zx_frame_sizes[id];
  }
  const ZxFunction *fn = &r->program.functions[id];
#ifdef ZIRAN_GUEST_LLVM
  zx_ready_function(r, id);
#else
  if (fn->body) {
    zx_lazy_function(r, id);
  }
#endif
  return (FrameSize){fn->registers, fn->locals};
}

void zx_ir_scalar_enter(Invocation *parent, Invocation *ctx, const ZxValue *closure,
                        ZxValue **registers, ZxValue **locals, const ZxValue *arguments,
                        uint32_t id) {
  ZxRuntime *r = parent->runtime;
  const ZxFunction *fn = &r->program.functions[id];
  const FrameSize size = entered_size(r, id);
  invocation_start(ctx, r, arguments, fn->arity);
#ifdef ZIRAN_GUEST_LLVM
  ctx->guest = parent->guest;
  ctx->guest_owner = parent->guest_owner;
  if (ctx->guest) {
    zx_guest_compiled_hit(ctx->guest, ctx->guest_owner, id);
  }
#endif
#ifdef ZIRAN_NATIVE_COUNTS
  __atomic_fetch_add(&counts[id], UINT64_C(1), __ATOMIC_RELAXED);
#endif
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
  if (zx_execution_profile) {
    zx_count_entry(r, id, 1);
    ctx->span = zx_module_enter(r, id, "aot");
  }
#endif
  /* The emitter proved exact Number arguments and the live identity check
   * established this synchronous capture-free target. Keep checked chunk
   * growth and depth errors in the same shared entry used by the executor. */
  zx_enter_untyped(r, &ctx->native.frame, *closure, arguments, fn->arity,
                   size.registers, size.locals, fn->arity);
  *registers = ctx->native.frame.registers;
  *locals = ctx->native.frame.locals;
  r->frame = &ctx->native.frame;
  zx_heap_safepoint(r);
}

void zx_ir_scalar_leave(Invocation *ctx, ZxValue *result) {
  (void)result;
  zx_leave_frame(ctx->runtime, &ctx->native.frame);
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
  zx_module_leave(ctx->span);
#endif
}

/* Direct edges and proven module-slot calls enter a capture-free target
   through its body with a caller-built argument buffer: no closure resolution
   or generic call gates, one checked frame. Arguments ride in the buffer the
   body reads through its frame, so variadic entries keep every argument. */
static void direct_enter(Invocation *parent, Invocation *ctx, ZxValue closure,
                         const ZxValue *arguments, uint32_t count, uint32_t id,
                         ZxValue **registers, ZxValue **locals) {
  ZxRuntime *r = parent->runtime;
  const ZxFunction *fn = &r->program.functions[id];
  const FrameSize size = entered_size(r, id);
  invocation_start(ctx, r, arguments, count);
#ifdef ZIRAN_GUEST_LLVM
  ctx->guest = parent->guest;
  ctx->guest_owner = parent->guest_owner;
  if (ctx->guest) {
    zx_guest_compiled_hit(ctx->guest, ctx->guest_owner, id);
  }
#endif
#ifdef ZIRAN_NATIVE_COUNTS
  __atomic_fetch_add(&counts[id], UINT64_C(1), __ATOMIC_RELAXED);
#endif
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
  if (zx_execution_profile) {
    zx_count_entry(r, id, 1);
    ctx->span = zx_module_enter(r, id, "aot");
  }
#endif
  /* The emitter proved the capture-free target. Checked chunk growth and
     depth errors stay in the same shared entry the executor uses. */
  zx_enter_untyped(r, &ctx->native.frame, closure, arguments, count, size.registers,
                   size.locals, fn->arity);
  *registers = ctx->native.frame.registers;
  *locals = ctx->native.frame.locals;
  r->frame = &ctx->native.frame;
  zx_heap_safepoint(r);
}

void zx_ir_direct_enter_id(Invocation *parent, Invocation *ctx, uint32_t id,
                           const ZxValue *arguments, uint32_t count,
                           ZxValue **registers, ZxValue **locals) {
  direct_enter(parent, ctx, zx_direct_closure(parent->runtime, id), arguments, count,
               id, registers, locals);
}

/* The closure and the result cross the LLVM boundary by pointer: the IR
   %Value aggregate and the C ZxValue disagree under the SysV classification
   rules (SSE class for the double field), so by-value forms would lower to
   different registers on each side. */
void zx_ir_direct_enter_value(Invocation *parent, Invocation *ctx,
                              const ZxValue *closure, const ZxValue *arguments,
                              uint32_t count, uint32_t id, ZxValue **registers,
                              ZxValue **locals) {
  direct_enter(parent, ctx, *closure, arguments, count, id, registers, locals);
}

void zx_ir_direct_leave(Invocation *ctx, ZxValue *result) {
  (void)result;
  zx_leave_frame(ctx->runtime, &ctx->native.frame);
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
  zx_module_leave(ctx->span);
#endif
}

/* Whether each argument has its declared type. Missing ones are for the entry. */
static inline int arguments_match(const ZxFunction *fn, const ZxValue *args,
                                  size_t argc) {
  for (uint32_t i = 0; argc >= fn->arity && i < fn->arity; i++) {
    if (!zx_parameter_matches(fn->parameters[i], args + i)) {
      return 0;
    }
  }
  return 1;
}

enum EntryKind { CHECKED_ENTRY, UNTYPED_ENTRY, GUEST_ENTRY };

/* Specialize each entry before laying out its frame. Passing the entry kind
 * through a second call adds stack traffic on every invocation. */
#if defined(__GNUC__)
__attribute__((always_inline))
#endif
static inline ZxValue
invoke(Body body, ZxRuntime *r, ZxValue closure, const ZxValue *args, size_t argc,
       enum EntryKind entry) {
  uint32_t id = closure.heap->function;
#ifdef ZIRAN_NATIVE_COUNTS
  if (entry != GUEST_ENTRY) {
    __atomic_fetch_add(&counts[id], UINT64_C(1), __ATOMIC_RELAXED);
  }
#endif
#ifdef ZX_RESUMABLE
  /* The call can wait while this function is left, so its record is on the value stack
     below the registers. */
  const int last = zx_was_last(r);
  ZxStackChunk *stack;
  size_t used;
  Invocation *ctx = zx_stack_record(r, sizeof *ctx, &stack, &used);
#else
  Invocation own, *ctx = &own;
#endif
  const ZxFunction *fn = &r->program.functions[id];
  const FrameSize size = entered_size(r, id);
  invocation_start(ctx, r, args, argc);
#ifdef ZIRAN_GUEST_LLVM
  if (entry == GUEST_ENTRY) {
    ctx->guest = zx_guest_state(r);
    ctx->guest_owner = id;
  }
#endif
  ZxFrame *f = &ctx->native.frame;
  if (entry == UNTYPED_ENTRY || arguments_match(fn, args, argc)) {
    zx_enter_untyped(r, f, closure, args, argc, size.registers, size.locals, fn->arity);
  } else {
    *f = zx_native_frame(r, closure, args, argc, size.registers); /* Reports it. */
  }
#ifdef ZX_RESUMABLE
  f->stack = stack;
  f->stack_used = used;
  f->entered = (unsigned char)last;
  f->hosted = 1;
#endif
  r->frame = f;
  zx_heap_safepoint(r);
  uint32_t result = body(ctx, f->registers, args, f->locals,
                         argc > UINT32_MAX ? UINT32_MAX : (uint32_t)argc);
  ZxValue value = zx_read_value(zx_frame_register(f, result));
  zx_leave_frame(r, f);
  return value;
}

static ZxValue enter(ZxRuntime *r, ZxValue closure, const ZxValue *args, size_t argc) {
  uint32_t id = closure.heap->function;
  return invoke(zx_bodies[id], r, closure, args, argc, CHECKED_ENTRY);
}

static ZxValue enter_any(ZxRuntime *r, ZxValue closure, const ZxValue *args,
                         size_t argc) {
  uint32_t id = closure.heap->function;
  return invoke(zx_bodies[id], r, closure, args, argc, UNTYPED_ENTRY);
}

#ifdef ZX_GUARDED_ENTRY
/* Only GPU objects with checked read-only paths supply this table. Keep the
   reference local to this image even if another AOT library is loaded. */
/* The high bit is set only when every initial register value is dead.
   Older objects contain just the slot count and still get a cleared frame. */
enum { GUARDED_WRITTEN = 128 };

extern const uint8_t zx_guarded_slots[] __attribute__((weak, visibility("hidden")));

/* A null context tells the body to stop before a helper or call. Its only
   writes are to private registers. Release them before retrying with a frame
   so recursive calls do not accumulate a second stack of temporaries. */
__attribute__((noinline)) static int try_guarded(uint32_t id, const ZxValue *args,
                                                 uint32_t argc, ZxValue *result) {
  ZxValue values[32];
  uint32_t descriptor = zx_guarded_slots[id];
  uint32_t slots = descriptor & (GUARDED_WRITTEN - 1);
  if (!(descriptor & GUARDED_WRITTEN)) {
    zx_clear_values(values, slots);
  }
  uint32_t index = zx_bodies[id](NULL, values, args, NULL, argc);
  if (index >= slots) {
    return 0;
  }
  *result = zx_read_value(values + index);
  return 1;
}

static ZxValue enter_guarded(ZxRuntime *r, ZxValue closure, const ZxValue *args,
                             size_t argc) {
  uint32_t id = closure.heap->function;
  const ZxFunction *fn = &r->program.functions[id];
  ZxValue result;
  if (argc >= fn->arity && argc <= UINT32_MAX && r->depth < ZX_CALL_DEPTH &&
      zx_stack_fits(r, &result) && zx_stack_spare(r, 2048) && !collection_due(r)
#if defined(ZIRAN_POSIX_RUNNER) || defined(ZIRAN_AOT)
      && !zx_execution_profile
#endif
      && try_guarded(id, args, (uint32_t)argc, &result)) {
    count_frameless(r, id);
    return result;
  }
  return enter_any(r, closure, args, argc);
}
#endif

/* The image reader installs immutable signatures before lazy body decoding.
 * Select the entry once. Keep frameless bodies on the normal call path so
 * zx_ir_call can still pass them a single result slot. Both frame entries
 * check depth, argument count and stack space. */
static ZxNative compiled_entry(const ZxFunction *fn, uint32_t id) {
  if (zx_frameless[id]) {
    return enter;
  }
  for (uint32_t i = 0; i < fn->arity; i++) {
    if (fn->parameters[i] != 255) {
      return enter;
    }
  }
#ifdef ZX_GUARDED_ENTRY
  if (zx_guarded_slots) {
    unsigned slots = zx_guarded_slots[id] & (GUARDED_WRITTEN - 1);
    if (slots && slots <= 32) {
      return enter_guarded;
    }
  }
#endif
  return enter_any;
}

#ifdef ZIRAN_GUEST_LLVM
ZxValue zx_guest_enter(ZxRuntime *r, ZxValue closure, const ZxValue *args,
                       size_t argc) {
  Body body = (Body)zx_guest_address(zx_guest_state(r), closure.heap->function);
  return invoke(body, r, closure, args, argc, GUEST_ENTRY);
}

/* Only the operations available to the ordinary compiled executor can be
   referenced by the emitter. No lookup of host exports by guest strings. */
#define SYMBOL(name) {#name, (void (*)(void))name}
const ZxGuestSymbol zx_guest_symbols[] = {SYMBOL(zx_ir_scalar_leaf),
                                          SYMBOL(zx_ir_units),
                                          SYMBOL(zx_ir_text_order),
                                          SYMBOL(zx_ir_digits),
                                          SYMBOL(zx_ir_number_text),
                                          SYMBOL(zx_ir_text_part),
                                          SYMBOL(zx_ir_text_search),
                                          SYMBOL(zx_ir_table),
                                          SYMBOL(zx_ir_text_concat),
                                          SYMBOL(zx_ir_table_method),
                                          SYMBOL(zx_ir_table_apply),
                                          SYMBOL(zx_ir_text_append),
                                          SYMBOL(zx_ir_text_made),
                                          SYMBOL(zx_ir_method),
                                          SYMBOL(zx_ir_made),
                                          SYMBOL(zx_ir_room),
                                          SYMBOL(zx_ir_scalar_enter),
                                          SYMBOL(zx_ir_scalar_leave),
                                          SYMBOL(zx_ir_rest_array),
                                          SYMBOL(zx_ir_byte_get),
                                          SYMBOL(zx_ir_truth),
                                          SYMBOL(zx_ir_poll),
                                          SYMBOL(zx_ir_typed_calls),
                                          SYMBOL(zx_ir_typed_memory),
                                          SYMBOL(zx_ir_typed_enter),
                                          SYMBOL(zx_ir_call_checked),
                                          SYMBOL(zx_ir_memory),
                                          SYMBOL(zx_ir_memory_copy),
                                          SYMBOL(zx_ir_typed_i32),
                                          SYMBOL(zx_ir_typed_i64),
                                          SYMBOL(zx_ir_typed_trap),
                                          SYMBOL(zx_ir_typed_failure),
                                          SYMBOL(zx_ir_typed_call),
                                          SYMBOL(zx_ir_backedge),
                                          SYMBOL(zx_ir_missing_return),
                                          SYMBOL(zx_ir_result_type),
                                          SYMBOL(zx_ir_call),
                                          SYMBOL(zx_ir_call_this),
                                          SYMBOL(zx_ir_direct_enter_id),
                                          SYMBOL(zx_ir_direct_enter_value),
                                          SYMBOL(zx_ir_direct_leave),
#define ZX_COMPILED_OPS
#define ZX_INSTRUCTION(name, id, count, ...) SYMBOL(zx_op_##name),
#include "instructions.def"
#undef ZX_INSTRUCTION
#undef ZX_COMPILED_OPS
                                          {NULL, NULL}};
#undef SYMBOL
#endif

static void bind_leaves(ZxRuntime *r) {
#ifndef ZIRAN_NATIVE_COUNTS
  for (uint32_t i = 0; i < zx_leaf_count; i++) {
    r->program.functions[zx_leaves[i].id].leaf = zx_leaves[i].call;
  }
#else
  (void)r; /* Every entry counts. */
#endif
}

void zx_native_bind(ZxRuntime *r) {
  if (r->program.function_count != zx_body_count) {
    zx_error("compiled function count mismatch");
  }
#ifdef ZIRAN_NATIVE_COUNTS
  for (uint32_t i = 0; i < zx_body_count; i++) {
    if (!zx_bodies[i]) {
      zx_error("native counts require a build without a native profile");
    }
  }
  prepare_counts();
#endif
  for (uint32_t i = 0; i < zx_body_count; i++) {
    /* A null slot occurs only for explicitly unselected profile entries. */
    ZxFunction *fn = &r->program.functions[i];
    fn->native = zx_bodies[i] ? compiled_entry(fn, i) : zx_interpret;
    fn->leaf = NULL;
  }
  bind_leaves(r);
}
#ifdef ZIRAN_AOT
__attribute__((visibility("default"))) int
zx_bind_aot_v2(ZxRuntime *r, const char *digest, const uint32_t *layout, size_t bytes) {
  if (!zx_same_native_layout(layout, bytes) || strcmp(digest, zx_image_digest) ||
      r->program.function_count != zx_body_count) {
    return 0;
  }
  zx_native_bind(r);
  return 1;
}

/* Adds the compiled functions of a running program. The others stay as they are. */
__attribute__((visibility("default"))) int
zx_bind_hot_v1(ZxRuntime *r, const char *digest, const uint32_t *layout, size_t bytes) {
  if (!zx_same_native_layout(layout, bytes) || strcmp(digest, zx_image_digest) ||
      r->program.function_count != zx_body_count) {
    return 0;
  }
  for (uint32_t i = 0; i < zx_body_count; i++) {
    if (zx_bodies[i]) {
      zx_steps_replace(r, i, compiled_entry(&r->program.functions[i], i));
    }
  }
  bind_leaves(r);
  return 1;
}
#endif
#ifdef ZX_LIVE_CODE
#include "wasm/live.h"
#endif
