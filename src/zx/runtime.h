#ifndef ZIRAN_ZX_RUNTIME_H
#define ZIRAN_ZX_RUNTIME_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct ZxHeap ZxHeap;
typedef struct ZxRuntime ZxRuntime;
typedef struct ZxFrame ZxFrame;
typedef struct ZxRoots ZxRoots;
typedef struct ZxFunction ZxFunction;
typedef struct ZxModule ZxModule;
typedef struct ZxProgram ZxProgram;

#define ZX_ERROR_CLASSES(X)                                                            \
  X(ZX_BUILTIN_ERROR, Error)                                                           \
  X(ZX_BUILTIN_EVAL_ERROR, EvalError)                                                  \
  X(ZX_BUILTIN_RANGE_ERROR, RangeError)                                                \
  X(ZX_BUILTIN_REFERENCE_ERROR, ReferenceError)                                        \
  X(ZX_BUILTIN_SYNTAX_ERROR, SyntaxError)                                              \
  X(ZX_BUILTIN_TYPE_ERROR, TypeError)                                                  \
  X(ZX_BUILTIN_URI_ERROR, URIError)                                                    \
  X(ZX_BUILTIN_AGGREGATE_ERROR, AggregateError)                                        \
  X(ZX_BUILTIN_SUPPRESSED_ERROR, SuppressedError)

enum {
  ZX_BUILTIN_FOCUS = 29,
  ZX_BUILTIN_SIN,
  ZX_BUILTIN_COS,
  ZX_BUILTIN_NUMBER,
  ZX_BUILTIN_TAN,
  ZX_BUILTIN_ASIN,
  ZX_BUILTIN_ACOS,
  ZX_BUILTIN_ATAN,
  ZX_BUILTIN_ATAN2,
  ZX_BUILTIN_POW,
  ZX_BUILTIN_EXP,
  ZX_BUILTIN_LOG,
  ZX_BUILTIN_LOG2,
  ZX_BUILTIN_LOG10,
  ZX_BUILTIN_ROUND,
  ZX_BUILTIN_SIGN,
  ZX_BUILTIN_CBRT,
  ZX_BUILTIN_HYPOT,
  ZX_BUILTIN_DROPPED,
  ZX_BUILTIN_MONITOR_BOUNDS,
  ZX_BUILTIN_WINDOW_BOUNDS,
  ZX_BUILTIN_REQUEST_CLOSE,
  ZX_BUILTIN_CLOSE,
  ZX_BUILTIN_UI_CAPABILITIES,
  ZX_BUILTIN_HOST_LOCALE,
  ZX_BUILTIN_QUERY_SELECTOR,
  ZX_BUILTIN_ELEMENT_BY_ID,
  ZX_BUILTIN_DOCUMENT,
  ZX_BUILTIN_NUMERIC_ARRAY,
  ZX_BUILTIN_PROMISE,
  ZX_BUILTIN_PROMISE_RESOLVE,
  ZX_BUILTIN_PROMISE_REJECT,
  ZX_BUILTIN_PROMISE_WITH_RESOLVERS,
  ZX_BUILTIN_PROMISE_INFO,
  ZX_BUILTIN_TASK_PROMISE,
  ZX_BUILTIN_PROTECT,
  ZX_BUILTIN_FROM_CODE_POINT,
  ZX_BUILTIN_ACOSH,
  ZX_BUILTIN_ASINH,
  ZX_BUILTIN_ATANH,
  ZX_BUILTIN_CLZ32,
  ZX_BUILTIN_COSH,
  ZX_BUILTIN_EXPM1,
  ZX_BUILTIN_FROUND,
  ZX_BUILTIN_F16ROUND,
  ZX_BUILTIN_LOG1P,
  ZX_BUILTIN_SINH,
  ZX_BUILTIN_TANH,
  ZX_BUILTIN_IMUL,
  ZX_BUILTIN_RANDOM,
  ZX_BUILTIN_IS_FINITE,
  ZX_BUILTIN_IS_INTEGER,
  ZX_BUILTIN_IS_NAN,
  ZX_BUILTIN_IS_SAFE_INTEGER,
  ZX_BUILTIN_PARSE_FLOAT,
  ZX_BUILTIN_PARSE_INT,
  ZX_BUILTIN_ARRAY_FROM,
  ZX_BUILTIN_ARRAY_OF,
  ZX_BUILTIN_DOM_PARSER,
  ZX_BUILTIN_PARSE_HTML_UNSAFE,
  ZX_BUILTIN_C_STREAM,
  ZX_BUILTIN_C_CLOCK,
  ZX_BUILTIN_C_TERMINATE,
  ZX_BUILTIN_C_ENVIRONMENT,
  ZX_BUILTIN_C_SYSTEM,
  ZX_BUILTIN_DATE,
  ZX_BUILTIN_DATE_PARSE,
  ZX_BUILTIN_DATE_UTC,
  ZX_BUILTIN_DATE_STRING,
  ZX_BUILTIN_PROMISE_ALL,
  ZX_BUILTIN_PROMISE_ALL_SETTLED,
  ZX_BUILTIN_PROMISE_ANY,
  ZX_BUILTIN_PROMISE_RACE,
  ZX_BUILTIN_PROMISE_TRY,
  ZX_BUILTIN_GET_PROTOTYPE_OF,
  ZX_BUILTIN_PROTOTYPE,
  ZX_BUILTIN_MAP,
  ZX_BUILTIN_SET,
  ZX_BUILTIN_WEAK_MAP,
  ZX_BUILTIN_WEAK_SET,
  ZX_BUILTIN_WEAK_REF,
  ZX_BUILTIN_FINALIZATION_REGISTRY,
  ZX_BUILTIN_MAP_GROUP_BY,
  ZX_BUILTIN_ARRAY,
  ZX_BUILTIN_ARRAY_FROM_ASYNC,
  ZX_BUILTIN_BIGINT,
  ZX_BUILTIN_BIGINT_AS_INT_N,
  ZX_BUILTIN_BIGINT_AS_UINT_N,
  ZX_BUILTIN_PRIVATE_RECEIVER,

#define ZX_ERROR_ENUM(id, name) id,
  ZX_ERROR_CLASSES(ZX_ERROR_ENUM)
#undef ZX_ERROR_ENUM
      ZX_BUILTIN_IS_ERROR,
  ZX_BUILTIN_SYMBOL,
  ZX_BUILTIN_SYMBOL_FOR,
  ZX_BUILTIN_SYMBOL_KEY_FOR,
  ZX_BUILTIN_WELL_KNOWN_SYMBOL,
  ZX_BUILTIN_OBJECT_SYMBOLS,
  ZX_BUILTIN_JSX_BINDING,
  ZX_BUILTIN_ITERATOR_FROM,
  ZX_BUILTIN_IS_ITERATOR,
  ZX_BUILTIN_OBJECT_VALUES,
  ZX_BUILTIN_OBJECT_NAMES,
  ZX_BUILTIN_OBJECT_ENTRIES,
  ZX_BUILTIN_OBJECT_FROM_ENTRIES,
  ZX_BUILTIN_OBJECT_IS,
  ZX_BUILTIN_OBJECT_HAS_OWN,
  ZX_BUILTIN_OBJECT_GROUP_BY,
  ZX_BUILTIN_OBJECT_ASSIGN,
  ZX_BUILTIN_OBJECT,
  ZX_BUILTIN_OBJECT_DESCRIPTOR,
  ZX_BUILTIN_OBJECT_DESCRIPTORS,
  ZX_BUILTIN_OBJECT_CREATE,
  ZX_BUILTIN_OBJECT_DEFINE,
  ZX_BUILTIN_OBJECT_DEFINE_MANY,
  ZX_BUILTIN_OBJECT_FREEZE,
  ZX_BUILTIN_OBJECT_SEAL,
  ZX_BUILTIN_OBJECT_PREVENT,
  ZX_BUILTIN_OBJECT_EXTENSIBLE,
  ZX_BUILTIN_OBJECT_FROZEN,
  ZX_BUILTIN_OBJECT_SEALED,
  ZX_BUILTIN_OBJECT_SET_PROTOTYPE,
  ZX_BUILTIN_REFLECT_GET,
  ZX_BUILTIN_REFLECT_SET,
  ZX_BUILTIN_REFLECT_HAS,
  ZX_BUILTIN_REFLECT_DESCRIPTOR,
  ZX_BUILTIN_REFLECT_KEYS,
  ZX_BUILTIN_REFLECT_DEFINE,
  ZX_BUILTIN_REFLECT_DELETE,
  ZX_BUILTIN_REFLECT_PROTOTYPE,
  ZX_BUILTIN_REFLECT_SET_PROTOTYPE,
  ZX_BUILTIN_REFLECT_EXTENSIBLE,
  ZX_BUILTIN_REFLECT_PREVENT,
  ZX_BUILTIN_REFLECT_APPLY,
  ZX_BUILTIN_DELETE,
  ZX_BUILTIN_REFLECT_CONSTRUCT,
  ZX_BUILTIN_PROXY,
  ZX_BUILTIN_REVOCABLE,
  ZX_BUILTIN_INTL,
  ZX_BUILTIN_ATOMICS,
  ZX_BUILTIN_REGEXP,
  ZX_BUILTIN_REGEXP_ESCAPE,
  ZX_BUILTIN_BOOLEAN,
  ZX_BUILTIN_GLOBAL_NAN,
  ZX_BUILTIN_GLOBAL_FINITE,
  ZX_BUILTIN_ENCODE_URI,
  ZX_BUILTIN_ENCODE_COMPONENT,
  ZX_BUILTIN_DECODE_URI,
  ZX_BUILTIN_DECODE_COMPONENT,
  ZX_BUILTIN_BOXED_IS,
  ZX_BUILTIN_FUNCTION_WRAP,
  ZX_BUILTIN_DISPOSABLE_STACK,
  ZX_BUILTIN_ASYNC_DISPOSABLE_STACK,
  ZX_BUILTIN_STRING_RAW,
  ZX_BUILTIN_TEMPLATE_OBJECT,
  ZX_BUILTIN_TEMPORAL,
  ZX_BUILTIN_CREATE_REALM,
  ZX_BUILTIN_DYNAMIC_IMPORT,
  ZX_BUILTIN_FOR_IN_KEYS,
  ZX_BUILTIN_ASYNC_GET,
  ZX_BUILTIN_ASYNC_RUN,
  ZX_BUILTIN_DELAY,
  ZX_BUILTIN_MAPPING,
  /* Neutral value machinery for compatibility modules: raw tables, packs,
     byte strings, metatable storage, tail requests and call inspection.
     Language behavior stays in the modules; these wrap engine primitives. */
  ZX_BUILTIN_TABLE_NEW,
  ZX_BUILTIN_TABLE_GET,
  ZX_BUILTIN_TABLE_SET,
  ZX_BUILTIN_TABLE_LENGTH,
  ZX_BUILTIN_TABLE_META,
  ZX_BUILTIN_TABLE_SET_META,
  ZX_BUILTIN_VALUE_META,
  ZX_BUILTIN_VALUE_SET_META,
  ZX_BUILTIN_SAME_VALUE,
  ZX_BUILTIN_IS_PACK,
  ZX_BUILTIN_MAKE_PACK,
  ZX_BUILTIN_AS_BYTES,
  ZX_BUILTIN_AS_TEXT,
  ZX_BUILTIN_BYTES_OF,
  ZX_BUILTIN_TAIL_REQUEST,
  ZX_BUILTIN_INVOKE_VALUES,
  ZX_BUILTIN_VALUE_ID,
  ZX_BUILTIN_IS_CLOSURE,
  ZX_BUILTIN_CALL_WITH_RECEIVER,
  ZX_BUILTIN_PARAMETER_TYPE,
  ZX_BUILTIN_VALUE_TYPE,
  ZX_BUILTIN_TABLE_ENTRY,
  ZX_BUILTIN_IS_BYTES,
  ZX_BUILTIN_FUNCTION_FIELD,
  ZX_BUILTIN_USERDATA_STATE,
  ZX_BUILTIN_IS_ACCESSOR,
  ZX_BUILTIN_SEQUENCE_LENGTH,
  ZX_BUILTIN_USERDATA_CLASS,
  /* Compiled Lua literals intern one source byte per unit, so their byte
     string is the units themselves; only real-Unicode text re-encodes. */
  ZX_BUILTIN_AS_LITERAL_BYTES,
  ZX_BUILTIN_COUNT
};

#define ZX_ERROR_CONSTRUCTOR(id)                                                       \
  ((id) >= ZX_BUILTIN_ERROR && (id) <= ZX_BUILTIN_SUPPRESSED_ERROR)

/* Math functions taking numbers: one argument, two arguments or any count. */
#define ZX_BUILTIN_MATH_UNARY(id)                                                      \
  (((id) >= 5 && (id) <= 9) || (id) == ZX_BUILTIN_SIN || (id) == ZX_BUILTIN_COS ||     \
   ((id) >= ZX_BUILTIN_TAN && (id) <= ZX_BUILTIN_ATAN) ||                              \
   ((id) >= ZX_BUILTIN_EXP && (id) <= ZX_BUILTIN_CBRT) ||                              \
   ((id) >= ZX_BUILTIN_ACOSH && (id) <= ZX_BUILTIN_TANH))
#define ZX_BUILTIN_MATH_BINARY(id)                                                     \
  ((id) == ZX_BUILTIN_ATAN2 || (id) == ZX_BUILTIN_POW || (id) == ZX_BUILTIN_IMUL)

/* Builtins have a fixed host ABI; portable callbacks can inspect extra arguments. */
static inline unsigned zx_builtin_arity(unsigned id) {
  if (id >= ZX_BUILTIN_TABLE_NEW && id < ZX_BUILTIN_COUNT) {
    if (id == ZX_BUILTIN_TABLE_SET || id == ZX_BUILTIN_CALL_WITH_RECEIVER) {
      return 3;
    }
    if (id == ZX_BUILTIN_TABLE_NEW || id == ZX_BUILTIN_TABLE_GET ||
        id == ZX_BUILTIN_TABLE_SET_META || id == ZX_BUILTIN_VALUE_SET_META ||
        id == ZX_BUILTIN_SAME_VALUE || id == ZX_BUILTIN_TAIL_REQUEST ||
        id == ZX_BUILTIN_INVOKE_VALUES || id == ZX_BUILTIN_PARAMETER_TYPE ||
        id == ZX_BUILTIN_TABLE_ENTRY || id == ZX_BUILTIN_FUNCTION_FIELD) {
      return 2;
    }
    return 1;
  }
  if (id == 3 || id == 18 || id == 26 || id == 27 || id == ZX_BUILTIN_DROPPED ||
      id == ZX_BUILTIN_MONITOR_BOUNDS || id == ZX_BUILTIN_REQUEST_CLOSE ||
      id == ZX_BUILTIN_CLOSE || id == ZX_BUILTIN_UI_CAPABILITIES ||
      id == ZX_BUILTIN_HOST_LOCALE || id == ZX_BUILTIN_DOCUMENT ||
      id == ZX_BUILTIN_PROMISE_WITH_RESOLVERS || id == ZX_BUILTIN_TASK_PROMISE ||
      id == ZX_BUILTIN_RANDOM || id == ZX_BUILTIN_ARRAY_OF ||
      id == ZX_BUILTIN_DOM_PARSER || id == ZX_BUILTIN_C_CLOCK ||
      id == ZX_BUILTIN_TEMPORAL || id == ZX_BUILTIN_CREATE_REALM) {
    return 0;
  }
  if (id == ZX_BUILTIN_WINDOW_BOUNDS || id == ZX_BUILTIN_ASYNC_RUN) {
    return 4;
  }
  if (id == 4 || id == 12 || id == 13 || id == 24 || id == ZX_BUILTIN_DYNAMIC_IMPORT) {
    return 3;
  }
  return id == 23 || id == ZX_BUILTIN_C_TERMINATE || id == ZX_BUILTIN_C_STREAM ||
                 id == ZX_BUILTIN_PARSE_INT || ZX_BUILTIN_MATH_BINARY(id) ||
                 id == ZX_BUILTIN_HYPOT || id == ZX_BUILTIN_MAPPING ||
                 id == ZX_BUILTIN_BIGINT_AS_INT_N || id == ZX_BUILTIN_BIGINT_AS_UINT_N
             ? 2
             : 1;
}

enum {
  ZX_VOID,
  ZX_NUMBER,
  ZX_BOOLEAN,
  ZX_STRING,
  ZX_ARRAY,
  ZX_OBJECT,
  ZX_FUNCTION,
  ZX_NULL,
  ZX_CELL,
  ZX_USERDATA,
  ZX_TABLE,
  ZX_PROMISE
};

/* ZX01 convention 1 accepts an argument pack and can return multiple values.
   Its functions read arguments with ARGUMENT/VARARGS and have no fixed arity. */
#define ZX_RESULT_PACK 254
/* ZxFunction.result marks async functions; every call returns a promise. */
#define ZX_RESULT_ASYNC 253

typedef struct {
  int type;

  /* The tag selects the payload. Numbers, booleans and internal scalar
     sentinels never contain pointers. Keep all IEEE-754 bits intact. */
  union {
    double number;
    ZxHeap *heap;
    /* A typed i64 register's bit pattern under an internal scalar tag. */
    uint64_t word;
  };
} ZxValue;

typedef ZxValue (*ZxNative)(ZxRuntime *, ZxValue, const ZxValue *, size_t);

typedef struct ZxNumberBatch ZxNumberBatch;
typedef int (*ZxBatchMethod)(const ZxNumberBatch *);
typedef struct ZxRows ZxRows;
typedef int (*ZxRowFunction)(ZxRows *);
/* Peek at one contiguous span of packed results, then commit only the
   results consumed. A provider ignores the generic-for state and control. */
typedef size_t (*ZxIteratorSpan)(ZxRuntime *, const ZxValue **rows, size_t consumed);

/* Describes the C data behind userdata values. The finalizer runs once when
   the collector frees an unreachable value or the runtime is disposed. */
typedef struct {
  const char *name;
  void (*finalize)(void *data);
  void (*trace)(void *data, void (*mark)(ZxValue));
} ZxClass;

typedef struct {
  const char *name;
  ZxNative function;
  ZxValue value;
  ZxBatchMethod batch;
  int writes;
  ZxRowFunction rows;
  ZxIteratorSpan iterator;
  /* Optional entry when the caller consumes only the first result. */
  ZxNative first;
} ZxNativeEntry;

typedef struct {
  char *mime;
  unsigned char *bytes;
  size_t length;
  ZxValue value;
} ZxResource;

typedef int (*ZxImageSource)(void *, int, const unsigned char **, size_t *,
                             const char **, int *);

/*
 * A module that supplies `{__ziranImage: n}` images. LOAD resolves handle N
 * to encoded bytes and their media type; RESULT hears whether they decoded.
 * Each provider owns the handles BASE + 1 .. BASE + ZX_IMAGE_SPAN - 1.
 */
typedef struct {
  ZxImageSource load;
  void (*result)(void *, int, int);
  void *host;
} ZxImageProvider;

/* Keep provider namespaces and their exclusive upper bound in signed handles.
 * Composed apps can load many independent image-producing modules. */
enum { ZX_IMAGE_SPAN = 1 << 24, ZX_IMAGE_PROVIDERS = INT32_MAX / ZX_IMAGE_SPAN };

/* Embedded first in a numeric view. Fixed non-shared words never move,
 * but their owning buffer can still detach between two operations. */
typedef struct {
  unsigned char *data;
  const int *detached;
} ZxViewSpan;

struct ZxHeap {
  ZxHeap *next;
  uint16_t type;
  int16_t builtin;

  union {
    uint32_t function;
    /* Immutable strings reuse the function slot for indexed property lookup. */
    uint32_t property_hash;
    /* Largest positive integer key ever stored in a table's hash part.
       UINT32_MAX means the bound saturated. No extra per-table storage. */
    uint32_t table_sparse_end;
    /* For userdata, nonzero only for fixed, non-shared Uint32Array views. */
    uint32_t fixed_words;
  };

  size_t length, capacity;

  union {
    uint16_t *text;
    void *data;
  };

  union {
    ZxValue *items;
    /* Strings have inline text and no value slots. Zero means uncounted. */
    size_t codepoints;
  };

  union {
    ZxValue *keys;
    /* Optional static property object in a native function's traced captures. */
    ZxValue *function_properties;
    /* Lazily created prototype of a compiled closure. */
    ZxHeap *closure_prototype;
    /* Non-default Array prototype, owned by the allocating realm. */
    ZxHeap *array_prototype;
    const ZxClass *userdata_class;
    ZxHeap *next_weak;
    char *byte_view;
  };

  /* NULL when unmarked. Doubles as a worklist link during collection. */
  ZxHeap *mark;
};

typedef struct {
  uint32_t op, count, *args;
} ZxInstruction;

struct ZxFunction {
  uint32_t name, module, arity, captures, locals, registers, length;
  uint32_t source_line;
  unsigned char result;
  /* Decoded operands may share the allocation that owns code. */
  unsigned char packed_operands;
  unsigned char *parameters;
  /* A decoded function whose every value is a bool, integer or float keeps
     its portable parameter types, its result type and then the result type
     of each instruction, else NULL. */
  unsigned char *types;
  /* A decoded function keeps the portable type of each parameter and of its
     result when one is i32, i64 or f32, which tags cannot express, else NULL.
     Linking a decoded image encodes those types again. */
  unsigned char *signature;
  /* Lua debug metadata: [first line, last line, capture-name...] string ids,
     plus the entry scope's [line, position, name, slot-flag...] pairs. Both
     are NULL when the function has none. The portable image carries both as
     records; neither is an instruction, so dispatch never sees them. */
  uint32_t *debug_info;
  uint32_t debug_info_count;
  uint32_t *debug_scope;
  uint32_t debug_scope_len;
  ZxInstruction *code;
  ZxNative native;
  /* Optional pure numeric entry using positional arguments directly. */
  ZxNative numeric;
  /* Resident images decode each body on its first call. `body` holds the
     byte offset of the undecoded wire body — 0 once decoded, and a record
     never starts at 0 — while `wire_signature` indexes the retained
     signature table the decode needs. `decode_gate` arbitrates a concurrent
     first call: 0 pending, 1 decoding, 2 decoded. */
  size_t body;
  uint32_t wire_signature;
  uint32_t decode_gate;
};

typedef struct {
  uint32_t name, slot;
  unsigned char type;
  /* Language-neutral public type descriptor index, UINT32_MAX when the
     export carries no descriptor. */
  uint32_t descriptor;
} ZxExport;

struct ZxModule {
  uint32_t id, init, slots, export_count;
  ZxExport *exports;
  ZxValue *globals;
  /* Portable type of each slot, or NULL when every slot is dynamic. */
  unsigned char *types;
};

struct ZxProgram {
  uint32_t string_count, module_count, function_count, root;
  uint32_t resource_count;
  ZxResource *resources;
  int32_t entry, view;
  ZxValue *strings;
  ZxModule *modules;
  ZxFunction *functions;
  /* Language-neutral public type descriptors for typed exports: a flat
     word table of interned entries, one entry's index being its offset.
     descriptor_strings holds the table word positions that carry string
     indices (UINT32_MAX for no name), so the linker can rebase them. */
  uint32_t descriptor_count, descriptor_words;
  uint32_t *descriptors;
  uint32_t descriptor_string_count;
  uint32_t *descriptor_strings;
  /* Resident image bytes: when set, undecoded function bodies and resource
     payloads read this image in place. A host-owned mapping supplies a release
     callback; memory supplied by an embedder remains borrowed. */
  const unsigned char *mapped;
  size_t mapped_size;
  void (*release_image)(const unsigned char *, size_t);
  struct ZxImageReader *reader;
};

typedef struct ZxStackChunk ZxStackChunk;

struct ZxStackChunk {
  ZxStackChunk *next;
  size_t used, capacity;
  ZxValue values[];
};

struct ZxFrame {
  ZxFrame *parent;
  ZxValue closure, *registers, *locals;
  uint32_t nregisters, nlocals, line;
  const uint32_t *debug_scope;
  size_t debug_count;
  ZxStackChunk *stack;
  size_t stack_used;
  /* Set while a native runs directly on this frame: the frame is the
     caller the native sees, not a nested call level. */
  unsigned native;
};

struct ZxRoots {
  ZxRoots *parent;
  ZxValue *values;
  size_t count;
};

/* One linear C memory per runtime; see memory.h. base and size lead the
   structure so native code can read them with a fixed two-field type. */
typedef struct ZxMemoryRef ZxMemoryRef;

typedef struct {
  unsigned char *base;
  uint32_t size, top;
  /* The running execution's shadow stack, allocated on first use with
     stack_bytes, or the default size when that is zero. */
  uint32_t stack, stack_limit, stack_bytes;
  uint32_t bins[32];
  unsigned char *ref_pages;
  ZxMemoryRef *refs;
  uint32_t ref_count, ref_capacity;
} ZxMemory;

struct ZxRuntime {
  ZxProgram program;
  ZxHeap *heap;
  ZxHeap *spare_string;
  struct ZxHeapPool *heap_pool;
  ZxHeap *interned_bytes[64];
  ZxHeap *short_ascii[128];
  ZxValue empty_pack;
  ZxValue direct_functions;
  ZxFrame *frame;
  ZxStackChunk *stack, *stack_base;
  ZxRoots *roots;
  size_t heap_count, next_collection, allocation_bytes, next_collection_bytes;
  ZxValue root, retained, styles, builtins[ZX_BUILTIN_COUNT];
  ZxValue prototypes, symbol_registry, well_known_symbols, intl;
  ZxValue active_realm;
  ZxValue atomics, atomic_waiters, temporal;
  ZxNative function_constructor;
  int (*host_constructor)(ZxNative);
  void (*promise_rejection)(ZxRuntime *, ZxValue, int handled);
  /* A command-line runner exits with this status after the program and its
     pending work have finished. A host service sets it for the program. */
  int exit_status;
  unsigned depth;
  ZxMemory memory;
  int initialized;
  void (*write)(void *, const char *, size_t);
  double (*now)(void *);
  void *host;
  int (*random_bytes)(void *, unsigned char *, size_t);
  ZxValue (*read_data)(ZxRuntime *, const char *, const char *, ZxValue);
  void (*write_data)(ZxRuntime *, const char *, const char *, ZxValue);
  void (*close_data)(ZxRuntime *);
  void *data_host;
  ZxValue (*viewport)(ZxRuntime *);
  ZxValue (*monitor_bounds)(ZxRuntime *);
  int (*window_bounds)(ZxRuntime *, int x, int y, int width, int height);
  int (*window_close)(ZxRuntime *, int force);
  ZxValue (*bounds)(ZxRuntime *, const char *);
  ZxValue (*dropped)(ZxRuntime *);
  void (*focus)(ZxRuntime *, const char *, int caret, int has_caret);
  /* Set while a UI host runs: a readable DESCRIPTOR wakes the UI loop for
     one onFrame pass, where the module that registered it drains it. ON 1
     adds and 0 removes; returns 0, or -1 when the host cannot watch it. */
  int (*wake)(ZxRuntime *, int descriptor, int on);
  ZxValue (*call_service)(ZxRuntime *, ZxValue name, ZxValue request);
  ZxValue (*call_value_service)(ZxRuntime *, ZxValue name, ZxValue request);
  int explicit_services;
  void (*close_services)(ZxRuntime *);
  void (*flush_services)(ZxRuntime *);
  void *service_host;
  void *apps_host;
  void *live_app;
  ZxImageProvider image_providers[ZX_IMAGE_PROVIDERS];
  int interpreted;
  /* Initial JSX values are valid only through the tree pass that creates them. */
  uint32_t jsx_generation;
  ZxNative lua_absolute, lua_floor;
  ZxNative lua_byte, lua_sub, lua_bxor, lua_table_concat;
  ZxNativeEntry *natives;
  size_t native_count, native_capacity;
  /* Named binding sets this host can admit for one embedded guest. */
  struct ZxGuestGrant *guest_grants;
  /* For a guest opened from a file: an open descriptor of the folder that
     image came from, which its granted bindings may read beneath; NULL for
     other runtimes. Owned by the opener. */
  const int *guest_folder;
  /* The runtime owning this guest, accessible only to native bindings. */
  ZxRuntime *guest_parent;
  ZxValue lua;
  ZxValue (*lua_userdata_finalizer)(ZxRuntime *, ZxValue);
  int lua_finalizing;
  void (*lua_debug_event)(ZxRuntime *, unsigned event, uint32_t line);
  int lua_debug_running;
  ZxValue (*error_text)(ZxRuntime *, ZxValue);
  void *async;
  /* Bounded per-runtime plans. Entries contain no heap references. */
  struct ZxTraceSite *trace_sites[8];
  /* Raw platform locale, owned by the host for this runtime's lifetime.
     A NULL value selects the process locale environment on native hosts. */
  const char *locale;
  /* The Lua compiler indexes the append-only program string pool lazily. */
  uint32_t *lua_string_table;
  size_t lua_string_capacity;
};

_Noreturn void zx_error(const char *, ...);
/* Describe a failed typed unbox: the read's field or index when the caller
   can identify it, the value's real type and the declared type, with the
   module, line and function. code and pc name the site when the interpreter
   has them, else NULL and zero. */
void zx_report_unbox(ZxRuntime *, ZxFrame *, const ZxInstruction *, uint32_t pc,
                     unsigned type, uint32_t source, ZxValue value);
ZxValue zx_apps_service(ZxRuntime *, ZxValue name, ZxValue request);
ZxValue zx_app_export_service(ZxRuntime *, const char *name, ZxValue request);
int zx_app_service_frame(ZxRuntime *, const char *name);
int zx_apps_prepare_ui(ZxRuntime *, const char *id, const char *expected_revision);
int zx_apps_run_request(ZxRuntime *);
int zx_apps_listen(ZxRuntime *);
int zx_apps_listener(ZxRuntime *);
int zx_apps_dispatch(ZxRuntime *);
void zx_apps_dispose(ZxRuntime *);
ZxValue zx_void(void);
ZxValue zx_number(double);
ZxValue zx_bigint_i64(ZxRuntime *, int64_t);
ZxValue zx_number_bits(uint64_t);
void zx_format_number(double, char *, size_t);
ZxValue zx_boolean(int);
ZxValue zx_null(void);
ZxValue zx_string(ZxRuntime *, const uint16_t *, size_t);
ZxValue zx_utf8(ZxRuntime *, const char *);
ZxValue zx_utf8_bytes(ZxRuntime *, const char *, size_t);
char *zx_to_utf8(ZxRuntime *, ZxValue);
char *zx_to_utf8_bytes(ZxRuntime *, ZxValue, size_t *);
/* Borrowed for the lifetime of a rooted Lua byte string. */
const char *zx_byte_view(ZxRuntime *, ZxValue);
ZxValue zx_text(ZxRuntime *, ZxValue);
ZxValue zx_import_request(ZxRuntime *, ZxValue, ZxValue, int *);
int zx_is_symbol(ZxValue);
ZxValue zx_array(ZxRuntime *, const ZxValue *, size_t);
int zx_collection_kind(ZxValue);
ZxValue zx_collection_new(ZxRuntime *, int);
void zx_collection_insert(ZxValue, ZxValue, ZxValue);
int zx_collection_next(ZxValue, size_t *, ZxValue *, ZxValue *);
int zx_buffer_attached(ZxValue);
int zx_buffer_transferable(ZxValue);
ZxValue zx_linear_buffer(ZxRuntime *, ZxValue previous, size_t bytes, int shared);
void zx_buffer_detach(ZxValue);
ZxValue zx_buffer_copy(ZxRuntime *, ZxValue);
ZxValue zx_view_storage(ZxValue);
/* A new typed array of KIND (a ZX_TA_* format from numeric_views.h) holding
   a copy of COUNT host-order elements. */
ZxValue zx_numeric_array(ZxRuntime *, int kind, const void *elements, size_t count);
/* The elements of a typed array with its format and length, or NULL for any
   other value. The storage stays valid until the runtime runs again. */
const void *zx_numeric_elements(ZxValue, int *kind, size_t *count);
ZxValue zx_copy_view(ZxRuntime *, ZxValue, ZxValue);
ZxValue zx_object(ZxRuntime *, const ZxValue *, const ZxValue *, size_t);
ZxValue zx_cell(ZxRuntime *, ZxValue);
ZxValue zx_closure(ZxRuntime *, uint32_t, const ZxValue *, size_t);
ZxValue zx_builtin(ZxRuntime *, unsigned);
struct tm;
void zx_local_time(double seconds, struct tm *local);
ZxValue zx_service(ZxRuntime *, ZxValue name);
ZxValue zx_value_service(ZxRuntime *, ZxValue name);
void zx_register_native(ZxRuntime *, const char *name, ZxNative function);
void zx_register_rows(ZxRuntime *, ZxNative, ZxRowFunction);
void zx_register_iterator(ZxRuntime *, ZxNative, ZxIteratorSpan);
void zx_register_first(ZxRuntime *, ZxNative, ZxNative);
ZxValue zx_native_first(ZxRuntime *, ZxValue, const ZxValue *, size_t, int);
void zx_register_batch_method(ZxRuntime *, ZxNative function, ZxBatchMethod batch,
                              int writes);
void zx_register_native_with_captures(ZxRuntime *, const char *name, ZxNative function,
                                      const ZxValue *captures, size_t count);
int zx_guest_native_allowed(ZxValue name);
ZxValue zx_guest_native(ZxRuntime *r, ZxValue name);
void zx_link_guest_natives(ZxRuntime *child, ZxRuntime *parent);

/* A grant links each NAME into a guest as FUNCTION, which may be a guest
   variant of the host's own binding; the list ends with a NULL name. */
typedef struct {
  const char *name;
  ZxNative function;
} ZxGuestBinding;

void zx_register_guest_grant(ZxRuntime *, const char *grant,
                             const ZxGuestBinding *bindings);
int zx_guest_grant_known(ZxRuntime *, const char *grant);
/* Whether GRANTS can all be linked into one guest: none links a name the
   reviewed guest list already admits, and no name is linked twice. */
int zx_guest_grants_compatible(ZxRuntime *, char *const *grants, size_t count);
/* Returns 0, without raising, when PARENT has no grant of that name or the
   guest already links one of its names. */
int zx_link_guest_grant(ZxRuntime *child, ZxRuntime *parent, const char *grant);
ZxValue zx_native(ZxRuntime *, ZxValue name);
ZxValue zx_native_closure(ZxRuntime *, ZxNative function, const ZxValue *captures,
                          size_t count);

/* A function in place of a method table handles (receiver, key) reads and
 * (receiver, key, value) writes. Other userdata retain the method-table ABI. */
enum { ZX_USERDATA_ACCESSOR = 1 };

ZxValue zx_userdata(ZxRuntime *, const ZxClass *, void *data, ZxValue methods);
void *zx_userdata_data(ZxValue, const ZxClass *);
const char *zx_type_name(ZxValue);
double zx_check_number(const ZxValue *args, size_t count, size_t index,
                       const char *function);
double zx_optional_number(const ZxValue *args, size_t count, size_t index,
                          double fallback, const char *function);
char *zx_check_string(ZxRuntime *, const ZxValue *args, size_t count, size_t index,
                      size_t *length, const char *function);
void *zx_check_userdata(const ZxValue *args, size_t count, size_t index,
                        const ZxClass *, const char *function);
ZxValue zx_resource(ZxRuntime *, uint32_t);
/* Adds a resource at run time, taking ownership of BYTES; returns its index. */
uint32_t zx_resource_append(ZxRuntime *, const char *mime, unsigned char *bytes,
                            size_t length);
/* Registers an image provider and returns the BASE of its handles. */
int zx_image_provider(ZxRuntime *, ZxImageSource load, void (*result)(void *, int, int),
                      void *host);
/* Removes the provider registered with HOST. */
void zx_image_provider_close(ZxRuntime *, void *host);
/* The provider for handle ID, or NULL. */
const ZxImageProvider *zx_image_provider_for(ZxRuntime *, int id);
ZxValue zx_get(ZxRuntime *, ZxValue, ZxValue);
void zx_set(ZxRuntime *, ZxValue, ZxValue, ZxValue);
int zx_has(ZxRuntime *, ZxValue, ZxValue);
void zx_object_delete(ZxRuntime *, ZxValue, ZxValue);
ZxValue zx_binary(ZxRuntime *, unsigned, ZxValue, ZxValue);
ZxValue zx_unary(ZxRuntime *, unsigned, ZxValue);
int zx_truth(ZxValue);
ZxValue zx_function_constructor(ZxRuntime *);
ZxValue zx_call(ZxRuntime *, ZxValue, const ZxValue *, size_t);
ZxValue zx_call_direct(ZxRuntime *, uint32_t, const ZxValue *, size_t);
ZxValue zx_direct_closure(ZxRuntime *, uint32_t);
ZxValue zx_call_values(ZxRuntime *, ZxValue, const ZxValue *, size_t);
ZxValue zx_call_sync_closure(ZxRuntime *, ZxValue, const ZxValue *, size_t);
ZxValue zx_method(ZxRuntime *, ZxValue, ZxValue, const ZxValue *, size_t);
void zx_stack_dispose(ZxStackChunk *);
ZxValue *zx_stack_values(ZxRuntime *, size_t count);
ZxFrame zx_frame(ZxRuntime *, ZxValue, const ZxValue *, size_t);
ZxFrame zx_native_frame(ZxRuntime *, ZxValue, const ZxValue *, size_t, uint32_t);
ZxValue zx_return(ZxRuntime *, ZxFrame *, ZxValue);

enum { ZX_LUA_DEBUG_STEP, ZX_LUA_DEBUG_LINE, ZX_LUA_DEBUG_CALL, ZX_LUA_DEBUG_RETURN };

/* A Lua function frame installs its entry scope (name/slot pairs of every
   debug-visible local) at call time. Returning fires the return hook. */
static inline void zx_debug_enter(ZxRuntime *r, ZxFrame *frame, ZxFunction *f) {
  frame->debug_scope = f->debug_scope;
  frame->debug_count = f->debug_scope_len;
  if (r->lua_debug_event && f->debug_scope) {
    r->lua_debug_event(r, ZX_LUA_DEBUG_CALL, 0);
  }
}

static inline void zx_leave_frame(ZxRuntime *r, ZxFrame *frame) {
  r->frame = frame->parent;
  r->depth--;
  r->stack = frame->stack;
  r->stack->used = frame->stack_used;
}

static inline ZxValue zx_debug_return(ZxRuntime *r, ZxFrame *frame, ZxValue value) {
  if (r->lua_debug_event && frame->debug_scope) {
    ZxRoots roots = {r->roots, &value, 1};
    r->roots = &roots;
    r->lua_debug_event(r, ZX_LUA_DEBUG_RETURN, 0);
    r->roots = roots.parent;
  }
  zx_leave_frame(r, frame);
  return value;
}

ZxValue *zx_register(ZxFrame *, uint32_t);
void zx_clear_registers(ZxFrame *, uint32_t first, uint32_t count);
ZxValue *zx_local(ZxFrame *, uint32_t);
ZxValue *zx_capture(ZxFrame *, uint32_t);
ZxValue zx_local_cell(ZxRuntime *, ZxFrame *, uint32_t);
ZxValue zx_capture_cell(ZxValue, uint32_t);
void zx_local_new(ZxRuntime *, ZxFrame *, uint32_t, ZxValue);
ZxValue *zx_global(ZxRuntime *, uint32_t, uint32_t);
void zx_load(ZxRuntime *, const unsigned char *, size_t);
void zx_load_file(ZxRuntime *, const char *);
/* Decodes an undecoded resident-image function; run_closure calls it before
   the first call executes the body. */
void zx_lazy_function(ZxRuntime *, uint32_t index);
/* The raw first-call decode, run under the gate by zx_lazy_function. */
void zx_decode_function(ZxRuntime *, uint32_t);
/* Frees the retained decode tables and releases the resident mapping. */
void zx_image_release(ZxProgram *);
/* Launch digest store: nonzero when the digest is recorded as verified, i.e.
   a launch of that image may skip the checked decode. Recording is the
   launch side of verify-once: the checks are paid when the image is first
   launched, never again. Desktop hosts only; absent elsewhere. */
int zx_digest_verified(const char digest[65]);
void zx_digest_record(const char digest[65]);
void zx_initialize(ZxRuntime *);
ZxValue zx_export(ZxRuntime *, const char *module_id, const char *name);
ZxValue zx_start(ZxRuntime *);
void zx_collect(ZxRuntime *);
void zx_safepoint(ZxRuntime *);
void zx_release_operands(ZxFunction *, uint32_t first, uint32_t end);
void zx_dispose_function(ZxFunction *);
void zx_clear_trace_sites(ZxRuntime *);
int zx_native_trace(ZxRuntime *, ZxFrame *, unsigned, unsigned, const uint8_t *,
                    ZxValue *const *);
void zx_dispose(ZxRuntime *);
ZxValue zx_interpret(ZxRuntime *, ZxValue, const ZxValue *, size_t);

/* Lua tables and semantics shared by the Lua frontend, its standard library
   and C modules. Strings created by Lua hold one byte per unit. */
ZxValue zx_table(ZxRuntime *, size_t array, size_t hash);
ZxValue zx_table_get(ZxValue table, ZxValue key);
ZxValue zx_table_get_text(ZxRuntime *, ZxValue table, const char *key);
void zx_table_set(ZxRuntime *, ZxValue table, ZxValue key, ZxValue value);
size_t zx_table_length(ZxValue table);
int zx_table_next(ZxValue table, ZxValue *key, ZxValue *value);
ZxValue zx_table_metatable(ZxValue table);
void zx_table_set_metatable(ZxValue table, ZxValue metatable);
int zx_lua_raw_equal(ZxValue, ZxValue);
int zx_lua_truth(ZxValue);
ZxValue zx_lua_globals(ZxRuntime *);
ZxValue zx_lua_registry(ZxRuntime *);
ZxValue zx_lua_metatable(ZxRuntime *, ZxValue);
void zx_lua_set_metatable(ZxRuntime *, ZxValue, ZxValue);
ZxValue zx_lua_metamethod(ZxRuntime *, ZxValue, const char *event);
ZxValue zx_lua_index(ZxRuntime *, ZxValue object, ZxValue key);
ZxValue zx_lua_index_named(ZxRuntime *, ZxValue object, ZxValue key, uint32_t name);
void zx_lua_set_index(ZxRuntime *, ZxValue object, ZxValue key, ZxValue value);
ZxValue zx_lua_arith(ZxRuntime *, unsigned op, ZxValue a, ZxValue b);
ZxValue zx_lua_arith_named(ZxRuntime *, unsigned op, ZxValue a, ZxValue b,
                           uint32_t name_a, uint32_t name_b);
ZxValue zx_lua_unary(ZxRuntime *, unsigned op, ZxValue a);
ZxValue zx_lua_compare(ZxRuntime *, unsigned op, ZxValue a, ZxValue b);
ZxValue zx_lua_concat(ZxRuntime *, const ZxValue *values, size_t count);
ZxValue zx_lua_call(ZxRuntime *, unsigned flags, ZxValue fn, const ZxValue *args,
                    size_t count);
ZxValue zx_lua_tail(ZxRuntime *, unsigned flags, ZxValue fn, const ZxValue *args,
                    size_t count);
ZxValue zx_lua_method(ZxRuntime *, unsigned flags, ZxValue object, ZxValue name,
                      const ZxValue *args, size_t count);
ZxValue zx_lua_table(ZxRuntime *, unsigned flags, uint32_t array, const ZxValue *values,
                     size_t count);
ZxValue zx_lua_values(ZxRuntime *, unsigned flags, const ZxValue *values, size_t count);
ZxValue zx_lua_varargs(ZxRuntime *, const ZxValue *args, size_t argc, uint32_t from);
ZxValue zx_lua_select(ZxValue values, uint32_t index);
ZxValue zx_lua_pack(ZxRuntime *, const ZxValue *values, size_t count);
size_t zx_lua_unpack(ZxValue values, const ZxValue **items);
int zx_lua_is_pack(ZxValue);
ZxValue zx_lua_first(ZxValue);
int zx_lua_sequence_length(ZxValue value, size_t *length);
ZxValue zx_lua_string(ZxRuntime *, const char *bytes, size_t length);
ZxValue zx_lua_literal(ZxRuntime *, uint32_t index, ZxValue text);
ZxValue zx_lua_bytes(ZxRuntime *, ZxValue string);
ZxValue zx_lua_literal_bytes(ZxRuntime *, ZxValue string);
ZxValue zx_lua_text(ZxRuntime *, ZxValue string);
ZxValue zx_lua_tostring(ZxRuntime *, ZxValue);
int zx_lua_tonumber(ZxValue, double *);
void zx_lua_format_number(double, char *, size_t);
_Noreturn void zx_throw(ZxRuntime *, ZxValue error);
/* Throws a new built-in error such as ZX_BUILTIN_TYPE_ERROR. */
_Noreturn void zx_throw_error(ZxRuntime *, int constructor, const char *message);
int zx_protected_call(ZxRuntime *, ZxValue fn, const ZxValue *args, size_t count,
                      ZxValue *result);
int zx_protected_call_handler(ZxRuntime *, ZxValue fn, const ZxValue *args,
                              size_t count, ZxValue handler, ZxValue *result);
int zx_protected_load(ZxRuntime *, const unsigned char *, size_t, char *message,
                      size_t message_size);
/* Trusted resident load: BYTES must stay valid for the runtime's lifetime. */
int zx_protected_load_trusted(ZxRuntime *, const unsigned char *, size_t, char *message,
                              size_t message_size);
/* Decodes one lazy resident-image function under a fresh protection frame so
   a failure releases its decode gate. */
int zx_protected_lazy_decode(ZxRuntime *, uint32_t index);
/* Re-raises the most recent caught error through the caller's protection. */
void zx_reraise(void);
/* Async functions, promises and awaited values. Calls to functions whose
   result byte is ZX_RESULT_ASYNC run up to their first await immediately.
   Runtime jobs use zx_async_call to queue work at a microtask checkpoint. */
ZxValue zx_promise_builtin(ZxRuntime *, int id, const ZxValue *, size_t);
ZxValue zx_promise_new(ZxRuntime *);
/* Hosts capture this opaque snapshot at registration, then invoke the callback
   with the same bindings even if another task dispatches it. */
ZxValue zx_async_context(ZxRuntime *);
int zx_context_call(ZxRuntime *, ZxValue context, ZxValue callback, const ZxValue *args,
                    size_t count, ZxValue *result);
#ifndef ZX_NO_ASYNC
extern const ZxClass zx_promise_class;
ZxValue zx_promise_combine(ZxRuntime *, int, ZxValue);
ZxValue zx_promise_react(ZxRuntime *, ZxValue, ZxValue, ZxValue);
int zx_intrinsic_promise_constructor(ZxRuntime *, ZxValue);
int zx_promise_resolver(ZxRuntime *, ZxValue);
int zx_promise_thenable(ZxRuntime *, ZxValue value, ZxValue *then);
#endif
ZxValue zx_call_receiver(ZxRuntime *, ZxValue fn, ZxValue receiver, const ZxValue *,
                         size_t);

static inline int zx_is_promise(ZxValue value) {
#ifdef ZX_NO_ASYNC
  (void)value;
  return 0;
#else
  return value.type == ZX_USERDATA && value.heap->userdata_class == &zx_promise_class;
#endif
}

ZxValue zx_promise_resolve(ZxRuntime *, ZxValue promise, ZxValue value);
ZxValue zx_promise_reject(ZxRuntime *, ZxValue promise, ZxValue error);
int zx_promise_settled(ZxValue);
ZxValue zx_promise_value(ZxValue);
int zx_promise_rejected(ZxValue);
int zx_promise_notify_unhandled(ZxValue);
ZxValue zx_async_start(ZxRuntime *, ZxValue fn, const ZxValue *args, size_t count);
ZxValue zx_async_call(ZxRuntime *, ZxValue fn, const ZxValue *args, size_t count);
#ifdef ZX_NO_ASYNC
ZxValue zx_await_unavailable(ZxRuntime *, ZxValue value);
#else
ZxValue zx_await(ZxRuntime *, ZxValue value);
#endif
ZxValue zx_closure_body_call(ZxRuntime *, ZxValue fn, const ZxValue *args,
                             size_t count);
int zx_protected_body_call(ZxRuntime *, ZxValue fn, const ZxValue *args, size_t count,
                           ZxValue *result);

double zx_async_time(void);
double zx_async_delay_ms(ZxRuntime *, double host_delay);
unsigned zx_async_wait_us(ZxRuntime *);
int zx_async_pending(ZxRuntime *);
/* Runs runnable async tasks and registered advance hooks; returns whether
   any task made progress. Hosts call it between events or while a program's
   root promise is still pending. */
int zx_async_pump(ZxRuntime *);
/* Event loops can bound the number of task resumptions per dispatch. A task
   waiting only on an external promise needs no polling until it wakes. */
int zx_async_ready(ZxRuntime *);
int zx_async_step(ZxRuntime *, size_t limit);

enum { ZX_FRAME_TASK_LIMIT = 64 };

void zx_async_advance(ZxRuntime *, void (*advance)(void *), void *host,
                      void (*dispose)(void *));
void zx_async_dispose(ZxRuntime *);
/* Spread lowering helpers; entries carry their kind in a leading number. */
ZxValue zx_spread_array(ZxRuntime *, const ZxValue *entries, size_t count);
ZxValue zx_spread_object(ZxRuntime *, const ZxValue *entries, size_t count);
ZxValue zx_call_spread(ZxRuntime *, ZxValue fn, const ZxValue *entries, size_t count);
ZxValue zx_method_spread(ZxRuntime *, ZxValue object, ZxValue name,
                         const ZxValue *entries, size_t count);
void zx_promise_then(ZxRuntime *, ZxValue promise,
                     void (*callback)(void *, ZxValue, int ok), void *host);
int zx_try_result(ZxValue array, ZxValue *value);
/* Runs BODY protectively. CATCHER (or void) receives a thrown value; FINISHER
   (or void) runs before an uncaught value propagates. The result is a
   [tag, value, mark] array: 0 normal body value, 1 uncaught error after the
   finisher, 5 caught value; transfer tags 2 return, 3 break and 4 continue
   cross the try boundary through the same protocol. */
ZxValue zx_try_call(ZxRuntime *, ZxValue body, ZxValue catcher, ZxValue finisher);
#endif
