#include <float.h>
#include "guard_ids.h"

static void create_array_element(ZxRuntime *, ZxValue, size_t, ZxValue);
static ZxValue math_sum_precise(ZxRuntime *, ZxValue, const ZxValue *, size_t);

/* A compiled body with an explicit receiver or an arguments binding has
 * private parameters. Keep those out of the callable's public signature. */
static ZxValue restricted_function_property(ZxRuntime *r, ZxValue fn,
                                            const ZxValue *args, size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "restricted strict mode function property");
  return zx_void();
}

static ZxValue strict_arguments(ZxRuntime *r, const ZxValue *args, size_t n) {
  ZxValue object = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < n; i++) {
    put_field(r, object, zx_text(r, zx_number(i)), args[i]);
  }
  ZxValue length = zx_utf8(r, "length"), callee = zx_utf8(r, "callee");
  put_field(r, object, length, zx_number(n));
  save_state(r, object, length, (PropertyState){.flags = PROP_WRITE | PROP_CONFIG});
  ZxValue deny = zx_native_closure(r, restricted_function_property, NULL, 0);
  put_field(r, object, callee, zx_void());
  save_state(r, object, callee, (PropertyState){PROP_ACCESSOR, deny, deny});
  return object;
}

static int native_function_is(ZxRuntime *r, ZxValue fn, ZxNative entry) {
  return fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_NATIVE &&
         fn.heap->function < r->native_count &&
         r->natives[fn.heap->function].function == entry;
}

static void builtin_field(ZxRuntime *r, ZxValue obj, const char *name, ZxValue value,
                          int flags) {
  ZxValue key = zx_utf8(r, name);
  put_field(r, obj, key, value);
  save_state(r, obj, key, (PropertyState){.flags = flags});
}

static void error_field(ZxRuntime *r, ZxValue obj, const char *key, ZxValue value) {
  builtin_field(r, obj, key, value, PROP_CONFIG | PROP_WRITE);
}

/* These methods are shared by every instance. Check the receiver's
 * primitive slot on each call so borrowed methods work across realms. */
static ZxValue primitive_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "missing primitive method receiver");
  return zx_void();
}

static ZxValue primitive_dispatch(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                                  const ZxValue *args, size_t n) {
  ZxValue kind = fn.heap->items[0], key = fn.heap->items[1];
  if (receiver.type == ZX_OBJECT && receiver.heap->data) {
    receiver = ((ObjectIndex *)receiver.heap->data)->boxed;
  }
  if (named(kind, "Boolean") && receiver.type == ZX_BOOLEAN) {
    return named(key, "valueOf") ? receiver : zx_text(r, receiver);
  }
  if (named(kind, "Symbol") && zx_is_symbol(receiver)) {
    if (named(key, "get description")) {
      return symbol_data(receiver)->description;
    }
    return named(key, "toString") ? symbol_text(r, receiver) : receiver;
  }
  if (named(kind, "BigInt") && big_data(receiver)) {
    return big_method(r, receiver, key, args, n);
  }
  property_error(r, "incompatible primitive method receiver");
  return zx_void();
}

static ZxValue error_stack_getter(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t n) {
  (void)r;
  (void)fn;
  (void)args;
  (void)n;
  return zx_void();
}

typedef struct {
  const char *name;
  int id;
} StaticMethod;

static const StaticMethod math_statics[] = {
    {"floor", 5},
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
    {"round", ZX_BUILTIN_ROUND},
    {"sign", ZX_BUILTIN_SIGN},
    {"cbrt", ZX_BUILTIN_CBRT},
    {"hypot", ZX_BUILTIN_HYPOT},
    {"acosh", ZX_BUILTIN_ACOSH},
    {"asinh", ZX_BUILTIN_ASINH},
    {"atanh", ZX_BUILTIN_ATANH},
    {"clz32", ZX_BUILTIN_CLZ32},
    {"cosh", ZX_BUILTIN_COSH},
    {"expm1", ZX_BUILTIN_EXPM1},
    {"fround", ZX_BUILTIN_FROUND},
    {"f16round", ZX_BUILTIN_F16ROUND},
    {"log1p", ZX_BUILTIN_LOG1P},
    {"sinh", ZX_BUILTIN_SINH},
    {"tanh", ZX_BUILTIN_TANH},
    {"imul", ZX_BUILTIN_IMUL},
    {"random", ZX_BUILTIN_RANDOM},
    {"trunc", 7},
    {"abs", 8},
    {"sqrt", 9},
    {"min", 10},
    {"max", 11},
};

static const StaticMethod array_statics[] = {{"from", ZX_BUILTIN_ARRAY_FROM},
                                             {"fromAsync", ZX_BUILTIN_ARRAY_FROM_ASYNC},
                                             {"isArray", 20},
                                             {"of", ZX_BUILTIN_ARRAY_OF}};

static const StaticMethod date_statics[] = {
    {"now", 18}, {"parse", ZX_BUILTIN_DATE_PARSE}, {"UTC", ZX_BUILTIN_DATE_UTC}};

static const StaticMethod number_statics[] = {
    {"isFinite", ZX_BUILTIN_IS_FINITE},
    {"isInteger", ZX_BUILTIN_IS_INTEGER},
    {"isNaN", ZX_BUILTIN_IS_NAN},
    {"isSafeInteger", ZX_BUILTIN_IS_SAFE_INTEGER},
    {"parseFloat", ZX_BUILTIN_PARSE_FLOAT},
    {"parseInt", ZX_BUILTIN_PARSE_INT}};

static const StaticMethod promise_statics[] = {
    {"all", ZX_BUILTIN_PROMISE_ALL},
    {"allSettled", ZX_BUILTIN_PROMISE_ALL_SETTLED},
    {"any", ZX_BUILTIN_PROMISE_ANY},
    {"race", ZX_BUILTIN_PROMISE_RACE},
    {"resolve", ZX_BUILTIN_PROMISE_RESOLVE},
    {"reject", ZX_BUILTIN_PROMISE_REJECT},
    {"try", ZX_BUILTIN_PROMISE_TRY},
    {"withResolvers", ZX_BUILTIN_PROMISE_WITH_RESOLVERS}};

static const StaticMethod string_statics[] = {
    {"fromCharCode", 22},
    {"fromCodePoint", ZX_BUILTIN_FROM_CODE_POINT},
    {"raw", ZX_BUILTIN_STRING_RAW}};

static const StaticMethod global_functions[] = {
    {"isNaN", ZX_BUILTIN_GLOBAL_NAN},
    {"isFinite", ZX_BUILTIN_GLOBAL_FINITE},
    {"encodeURI", ZX_BUILTIN_ENCODE_URI},
    {"encodeURIComponent", ZX_BUILTIN_ENCODE_COMPONENT},
    {"decodeURI", ZX_BUILTIN_DECODE_URI},
    {"decodeURIComponent", ZX_BUILTIN_DECODE_COMPONENT}};

static const StaticMethod object_statics[] = {
    {"assign", ZX_BUILTIN_OBJECT_ASSIGN},
    {"create", ZX_BUILTIN_OBJECT_CREATE},
    {"defineProperties", ZX_BUILTIN_OBJECT_DEFINE_MANY},
    {"defineProperty", ZX_BUILTIN_OBJECT_DEFINE},
    {"entries", ZX_BUILTIN_OBJECT_ENTRIES},
    {"freeze", ZX_BUILTIN_OBJECT_FREEZE},
    {"fromEntries", ZX_BUILTIN_OBJECT_FROM_ENTRIES},
    {"getOwnPropertyDescriptor", ZX_BUILTIN_OBJECT_DESCRIPTOR},
    {"getOwnPropertyDescriptors", ZX_BUILTIN_OBJECT_DESCRIPTORS},
    {"getOwnPropertyNames", ZX_BUILTIN_OBJECT_NAMES},
    {"getOwnPropertySymbols", ZX_BUILTIN_OBJECT_SYMBOLS},
    {"getPrototypeOf", ZX_BUILTIN_GET_PROTOTYPE_OF},
    {"groupBy", ZX_BUILTIN_OBJECT_GROUP_BY},
    {"hasOwn", ZX_BUILTIN_OBJECT_HAS_OWN},
    {"is", ZX_BUILTIN_OBJECT_IS},
    {"isExtensible", ZX_BUILTIN_OBJECT_EXTENSIBLE},
    {"isFrozen", ZX_BUILTIN_OBJECT_FROZEN},
    {"isSealed", ZX_BUILTIN_OBJECT_SEALED},
    {"keys", 21},
    {"preventExtensions", ZX_BUILTIN_OBJECT_PREVENT},
    {"seal", ZX_BUILTIN_OBJECT_SEAL},
    {"setPrototypeOf", ZX_BUILTIN_OBJECT_SET_PROTOTYPE},
    {"values", ZX_BUILTIN_OBJECT_VALUES}};

/* The species accessor is inherited by derived constructors. Its value is
 * the receiver, including when the getter is invoked explicitly. */
static ZxValue species_getter(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)r;
  (void)fn;
  (void)args;
  (void)n;
  return zx_void();
}

static ZxValue prototype_accessor(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue access_prototype(ZxRuntime *, ZxValue, ZxValue, const ZxValue *, size_t);

static void define_species(ZxRuntime *r, ZxValue fields) {
  ZxValue key = well_known_key(r, "species");
  put_field(r, fields, key, zx_void());
  save_state(r, fields, key,
             (PropertyState){.flags = PROP_ACCESSOR | PROP_CONFIG,
                             .get = zx_native_closure(r, species_getter, NULL, 0)});
}

#ifndef ZX_NO_ASYNC
static ZxValue promise_keyed(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue promise_combine(ZxRuntime *, int, ZxValue, ZxValue, int);
#endif

static ZxValue call_wrapped_function(ZxRuntime *, ZxValue, const ZxValue *, size_t);

/* A detached static method has no constructor receiver. The legacy builtin
 * operation, in contrast, encodes Promise itself as the receiver. */
static ZxValue promise_static_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t n) {
  return invoke_with_receiver(r, fn.heap->items[0], zx_void(), args, n);
}

static ZxValue function_fields(ZxRuntime *r, ZxValue fn, int create) {
  ZxHeap *h = fn.heap;
  if (h->builtin == ZX_HEAP_NATIVE && h->function_properties) {
    return *h->function_properties;
  }
  int species = h->builtin == ZX_BUILTIN_ARRAY || h->builtin == ZX_BUILTIN_MAP ||
                h->builtin == ZX_BUILTIN_SET || h->builtin == ZX_BUILTIN_REGEXP ||
                h->builtin == ZX_BUILTIN_PROMISE;
  if (!h->data && (create || species || h->builtin == ZX_BUILTIN_SYMBOL ||
                   h->builtin == 2 || h->builtin == ZX_BUILTIN_OBJECT ||
                   h->builtin == ZX_BUILTIN_NUMBER || h->builtin == ZX_BUILTIN_DATE)) {
    ZxValue fields = zx_object(r, NULL, NULL, 0);
    /* Materialize the lazy signature once, in property creation order.
     * From here on the record is authoritative, including after deletion. */
    const char *const signature[] = {"length", "name"};
    for (size_t i = 0; i < sizeof signature / sizeof *signature; i++) {
      ZxValue key = zx_utf8(r, signature[i]);
      ZxValue value = function_member(r, fn, key);
      if (value.type != ZX_VOID) {
        put_field(r, fields, key, value);
        save_state(r, fields, key, (PropertyState){.flags = PROP_CONFIG});
      }
    }
    h->data = fields.heap;
    if (h->builtin == ZX_HEAP_CLOSURE ||
        native_function_is(r, fn, call_wrapped_function)) {
      ZxValue proto = function_member(r, fn, zx_utf8(r, "prototype"));
      if (proto.type != ZX_VOID) {
        builtin_field(r, fields, "prototype", proto, PROP_WRITE);
      }
    }
    if (species) {
      define_species(r, fields);
    }
    const StaticMethod *methods = NULL;
    size_t count = 0;
    if (h->builtin == 2) {
      builtin_field(r, fields, "prototype",
                    intrinsic_prototype(r, zx_utf8(r, "String")), 0);
      methods = string_statics;
      count = sizeof string_statics / sizeof *string_statics;
    } else if (h->builtin == ZX_BUILTIN_OBJECT) {
      builtin_field(r, fields, "prototype",
                    intrinsic_prototype(r, zx_utf8(r, "Object")), 0);
      methods = object_statics;
      count = sizeof object_statics / sizeof *object_statics;
    } else if (h->builtin == ZX_BUILTIN_SYMBOL) {
      static const char *const keys[] = {"asyncDispose",
                                         "asyncIterator",
                                         "dispose",
                                         "hasInstance",
                                         "isConcatSpreadable",
                                         "iterator",
                                         "match",
                                         "matchAll",
                                         "metadata",
                                         "replace",
                                         "search",
                                         "species",
                                         "split",
                                         "toPrimitive",
                                         "toStringTag",
                                         "unscopables"};
      for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        builtin_field(r, fields, keys[i], well_known_key(r, keys[i]), 0);
      }
      builtin_field(r, fields, "for", zx_builtin(r, ZX_BUILTIN_SYMBOL_FOR),
                    PROP_WRITE | PROP_CONFIG);
      builtin_field(r, fields, "keyFor", zx_builtin(r, ZX_BUILTIN_SYMBOL_KEY_FOR),
                    PROP_WRITE | PROP_CONFIG);
    } else if (h->builtin == ZX_BUILTIN_DATE) {
      builtin_field(r, fields, "prototype", intrinsic_prototype(r, zx_utf8(r, "Date")),
                    0);
      methods = date_statics;
      count = sizeof date_statics / sizeof *date_statics;
    } else if (h->builtin == ZX_BUILTIN_NUMBER) {
      builtin_field(r, fields, "prototype",
                    intrinsic_prototype(r, zx_utf8(r, "Number")), 0);
      builtin_field(r, fields, "EPSILON", zx_number(DBL_EPSILON), 0);
      builtin_field(r, fields, "MAX_SAFE_INTEGER", zx_number(9007199254740991.), 0);
      builtin_field(r, fields, "MAX_VALUE", zx_number(DBL_MAX), 0);
      builtin_field(r, fields, "MIN_SAFE_INTEGER", zx_number(-9007199254740991.), 0);
      builtin_field(r, fields, "MIN_VALUE", zx_number(0x1p-1074), 0);
      builtin_field(r, fields, "NaN", zx_number(NAN), 0);
      builtin_field(r, fields, "NEGATIVE_INFINITY", zx_number(-INFINITY), 0);
      builtin_field(r, fields, "POSITIVE_INFINITY", zx_number(INFINITY), 0);
      methods = number_statics;
      count = sizeof number_statics / sizeof *number_statics;
    } else if (h->builtin == ZX_BUILTIN_ARRAY) {
      methods = array_statics;
      count = sizeof array_statics / sizeof *array_statics;
    } else if (h->builtin == ZX_BUILTIN_PROMISE) {
#ifndef ZX_NO_ASYNC
      const char *names[] = {"allKeyed", "allSettledKeyed"};
      for (size_t i = 0; i < 2; i++) {
        ZxValue mode =
            zx_number(i ? ZX_BUILTIN_PROMISE_ALL_SETTLED : ZX_BUILTIN_PROMISE_ALL);
        ZxValue fn = zx_native_closure(r, promise_keyed, &mode, 1);
        ZxValue props = function_fields(r, fn, 1);
        builtin_field(r, props, "name", zx_utf8(r, names[i]), PROP_CONFIG);
        builtin_field(r, props, "length", zx_number(1), PROP_CONFIG);
        builtin_field(r, fields, names[i], fn, PROP_CONFIG | PROP_WRITE);
      }
#endif
      methods = promise_statics;
      count = sizeof promise_statics / sizeof *promise_statics;
    }
    for (size_t i = 0; i < count; i++) {
      ZxValue method = zx_builtin(r, methods[i].id);
      if (h->builtin == ZX_BUILTIN_PROMISE) {
        ZxValue captures[] = {method, function_fields(r, method, 1)};
        method = zx_native_closure(r, promise_static_call, captures, 2);
        method.heap->function_properties = method.heap->items + 1;
      }
      builtin_field(r, fields, methods[i].name, method, PROP_CONFIG | PROP_WRITE);
    }
  }
  return h->data ? (ZxValue){ZX_OBJECT, .heap = h->data} : zx_void();
}

static const struct {
  int id;
  const char *name;
} constructors[] = {{ZX_BUILTIN_OBJECT, "Object"},
                    {ZX_BUILTIN_BOOLEAN, "Boolean"},
                    {ZX_BUILTIN_NUMBER, "Number"},
                    {2, "String"},
                    {ZX_BUILTIN_ARRAY, "Array"},
                    {ZX_BUILTIN_DATE, "Date"},
                    {ZX_BUILTIN_REGEXP, "RegExp"},
                    {ZX_BUILTIN_BIGINT, "BigInt"},
                    {ZX_BUILTIN_SYMBOL, "Symbol"},
                    {ZX_BUILTIN_PROMISE, "Promise"},

                    {ZX_BUILTIN_MAP, "Map"},
                    {ZX_BUILTIN_SET, "Set"},
                    {ZX_BUILTIN_WEAK_MAP, "WeakMap"},
                    {ZX_BUILTIN_WEAK_SET, "WeakSet"},
                    {ZX_BUILTIN_WEAK_REF, "WeakRef"},
                    {ZX_BUILTIN_FINALIZATION_REGISTRY, "FinalizationRegistry"},
                    {ZX_BUILTIN_DISPOSABLE_STACK, "DisposableStack"},
                    {ZX_BUILTIN_ASYNC_DISPOSABLE_STACK, "AsyncDisposableStack"},

#define ERROR_CTOR(id, name) {id, #name},
                    ZX_ERROR_CLASSES(ERROR_CTOR)
#undef ERROR_CTOR
};

/* A global may have been rebound since compilation, even to another wrapper
   of identical arity. Verify the private body and calling convention before
   running its inlined arithmetic. No call or allocation may occur in a batch. */
static int numeric_wrapper(ZxRuntime *r, ZxValue fn, unsigned target,
                           uint64_t captures) {
  if (!native_function_is(r, fn, call_wrapped_function) || fn.heap->length != 4) {
    return 0;
  }
  const ZxValue *saved = fn.heap->items;
  return saved[0].type == ZX_FUNCTION && saved[0].heap->builtin == ZX_HEAP_CLOSURE &&
         saved[0].heap->function == target && !zx_truth(saved[1]) &&
         saved[2].type == ZX_NUMBER && saved[2].number == ZX_WRAP_REST &&
         zx_numeric_closure(r, saved[0], captures);
}

int zx_numeric_binding(ZxRuntime *r, unsigned module, unsigned slot, unsigned target,
                       uint64_t captures) {
  return numeric_wrapper(r, *zx_global(r, module, slot), target, captures);
}

int zx_call_binding(ZxRuntime *r, ZxValue fn, ZxValue self, unsigned target,
                    unsigned receiver, unsigned arity) {
  if (r->depth >= 504 || target >= r->program.function_count ||
      !native_function_is(r, fn, call_wrapped_function) || fn.heap->length != 4) {
    return 0;
  }
  const ZxValue *saved = fn.heap->items;
  if (saved[0].type != ZX_FUNCTION || saved[0].heap->builtin != ZX_HEAP_CLOSURE ||
      saved[1].type != ZX_NUMBER || saved[2].type != ZX_NUMBER) {
    return 0;
  }
  const ZxFunction *body = r->program.functions + target;
  if (saved[0].heap->function == target && saved[1].number == receiver) {
    if (saved[2].number == 0) {
      int ok =
          body->arity == arity && !body->captures && zx_numeric_closure(r, saved[0], 0);
      return ok;
    }
    /* Exact numeric arguments make the private packed binder unobservable.
       Re-prove its logical signature; never equate private arity one with the
       public positional count, or skip the debug/GC/metadata-cell guards. */
    ZxPackedLeaf leaf;
    int ok = !receiver && saved[2].number == ZX_WRAP_REST && body->arity == 1 &&
             body->parameters[0] == ZX_ARRAY &&
             zx_analyze_call(&r->program, body, 0, &leaf) && leaf.arity == arity &&
             zx_numeric_closure(r, saved[0], leaf.captures);
    return ok;
  }
  /* Python bound members dispatch through a generated rest binder that
     spreads the captured self plus the private argument array onto the
     definition wrapper. Re-prove that exact protocol, the target binding,
     the self identity and the metadata cells before any scalar work. */
  if (saved[1].number != 0 || saved[2].number != ZX_WRAP_REST ||
      saved[3].type != ZX_NUMBER || saved[3].number != 0 ||
      saved[0].heap->length != 2 ||
      saved[0].heap->function >= r->program.function_count ||
      !zx_rest_binder(r->program.functions + saved[0].heap->function)) {
    return 0;
  }
  const ZxValue *dispatch = saved[0].heap->items;
  if (dispatch[1].type != ZX_CELL || !dispatch[1].heap ||
      dispatch[1].heap->length != 1 || dispatch[1].heap->items[0].type != ZX_OBJECT ||
      self.type != ZX_OBJECT || dispatch[1].heap->items[0].heap != self.heap) {
    return 0;
  }
  if (dispatch[0].type != ZX_CELL || !dispatch[0].heap ||
      dispatch[0].heap->length != 1) {
    return 0;
  }
  const ZxValue inner = dispatch[0].heap->items[0];
  if (inner.type != ZX_FUNCTION || inner.heap->builtin != ZX_HEAP_NATIVE ||
      inner.heap->length != 4 || inner.heap->items[0].type != ZX_FUNCTION ||
      inner.heap->items[0].heap->builtin != ZX_HEAP_CLOSURE ||
      inner.heap->items[0].heap->function != target ||
      inner.heap->items[1].type != ZX_NUMBER ||
      inner.heap->items[1].number != receiver ||
      inner.heap->items[2].type != ZX_NUMBER ||
      (inner.heap->items[2].number != 0 &&
       inner.heap->items[2].number != ZX_WRAP_REST) ||
      inner.heap->items[3].type != ZX_NUMBER || inner.heap->items[3].number != 0) {
    return 0;
  }
  ZxPackedLeaf leaf;
  int ok = zx_analyze_call(&r->program, body, receiver, &leaf) && leaf.arity == arity &&
           zx_numeric_closure(r, inner.heap->items[0], leaf.captures);
  return ok;
}

int zx_bound_binding(ZxRuntime *r, ZxValue self, unsigned marker, unsigned name,
                     unsigned target, uint64_t captures, unsigned receiver,
                     unsigned prepend, unsigned arity) {
  if (r->depth >= 504) {
    return 0;
  }
  ZxValue *tag = zx_plain_field(self, r->program.strings[marker]);
  ZxValue *fn = zx_plain_field(self, r->program.strings[name]);
  if (!tag || tag->type != ZX_FUNCTION || !fn) {
    return 0;
  }
  if (numeric_wrapper(r, *fn, target, captures)) {
    ZxPackedLeaf leaf;
    const ZxFunction *body = r->program.functions + target;
    if (!zx_analyze_call(&r->program, body, receiver != 0, &leaf) ||
        leaf.arity != arity || leaf.captures != captures ||
        !!leaf.receiver != (receiver != 0) ||
        (receiver ? leaf.prepend != prepend : leaf.prepend != 0)) {
      return 0;
    }
    ZxValue closure = fn->heap->items[0];
    if (!receiver || receiver > closure.heap->length ||
        closure.heap->items[receiver - 1].type != ZX_CELL ||
        !closure.heap->items[receiver - 1].heap) {
      return 0;
    }
    return equal(closure.heap->items[receiver - 1].heap->items[0], self) &&
           zx_default_prepend(r, r->program.strings[prepend]);
  }
  int ok = zx_call_binding(r, *fn, self, target, receiver, arity) &&
           (!receiver || zx_default_prepend(r, r->program.strings[prepend]));
  return ok;
}

/* A known public wrapper already identifies its calling convention. Do not
   test it against every builtin method and constructor on each direct call. */
static ZxValue invoke_wrapped(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                              const ZxValue *args, size_t n, ZxValue new_target) {
  ZxValue *saved = fn.heap->items;
  ZxFunction *body = &r->program.functions[saved[0].heap->function];
  size_t first = zx_truth(saved[1]), last = body->arity - zx_truth(saved[2]);
  size_t arity = body->arity, fixed = last - first;
  if (!first && last == arity && n == arity) {
    /* All arguments are already in the ABI order expected by the body.
       A native caller may pass a view into an array that the body resizes,
       so keep a stable, rooted snapshot even for exact calls. */
    if (arity <= 4) {
      ZxValue values[4];
      if (arity) {
        memcpy(values, args, arity * sizeof *values);
      }
      ZxRoots roots = {r->roots, values, arity};
      r->roots = &roots;
      ZxValue result = zx_call(r, saved[0], values, arity);
      r->roots = roots.parent;
      return result;
    }
  }
  if (!first && !last && arity == 1 && saved[2].type == ZX_NUMBER &&
      saved[2].number == ZX_WRAP_REST) {
    /* A proven scalar body cannot retain the input vector, allocate or run a
       callback. A guard miss has no effects. Only then materialize rest. */
    ZxValue result = {0};
#ifdef ZIRAN_POSIX_RUNNER
    ZxModuleSpan *span = NULL;
    if (zx_execution_profile &&
        (body->numeric || (!body->native && body->result != ZX_RESULT_PACK &&
                           ((ZxClosureHeap *)saved[0].heap)->scalar_cache))) {
      span = zx_module_enter(r, saved[0].heap->function,
                             body->numeric ? "aot-numeric" : "packed-numeric");
    }
#endif
    if (body->numeric) {
      result = body->numeric(r, saved[0], args, n);
    } else if (!body->native && body->result != ZX_RESULT_PACK) {
      const ZxPackedLeaf *leaf = ((ZxClosureHeap *)saved[0].heap)->scalar_cache;
      if (leaf) {
        zx_run_numeric_args(r, saved[0], args, n, leaf, &result);
      }
    }
#ifdef ZIRAN_POSIX_RUNNER
    if (span && result.type == ZX_VOID) {
      span->tier = "guard-miss";
    }
    zx_module_leave(span);
#endif
    if (result.type != ZX_VOID) {
#ifdef ZIRAN_POSIX_RUNNER
      zx_count_entry(r, saved[0].heap->function, body->native != NULL);
#endif
      return result;
    }
    ZxValue pack = zx_array(r, args, n);
    ZxRoots roots = {r->roots, &pack, 1};
    r->roots = &roots;
    result = zx_call(r, saved[0], &pack, 1);
    r->roots = roots.parent;
    return result;
  }
  ZxScratch scratch;
  ZxValue *frame = zx_scratch_begin(r, &scratch, arity);
  if (first) {
    frame[0] = saved[1].number == 2 ? new_target : receiver;
  }
  size_t provided = fixed < n ? fixed : n;
  if (provided) {
    memcpy(frame + first, args, provided * sizeof *args);
  }
  if (last < arity) {
    if (saved[2].type == ZX_NUMBER && saved[2].number == ZX_WRAP_REST) {
      frame[last] = zx_array(r, n > fixed ? args + fixed : NULL, n - provided);
    } else {
      frame[last] = strict_arguments(r, args, n);
    }
  }
  ZxValue result = zx_call(r, saved[0], frame, arity);
  zx_scratch_end(r, &scratch);
  return result;
}

static ZxValue call_wrapped_function(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                     size_t n) {
  return invoke_wrapped(r, fn, zx_void(), args, n, zx_void());
}

/* Calling the public constructor never enters the legacy implicit-new builtin. */
static ZxValue promise_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "Promise requires new");
  return zx_void();
}

static ZxValue call_bound_function(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t n) {
  ZxValue *saved = fn.heap->items;
  size_t count = saved[2].heap->length;
  if (!count) {
    return invoke_with_receiver(r, saved[0], saved[1], args, n);
  }
  if (n > SIZE_MAX - count) {
    property_error(r, "too many bound arguments");
  }
  ZxValue combined = heap(r, ZX_ARRAY, count + n);
  memcpy(combined.heap->items, saved[2].heap->items, count * sizeof *args);
  if (n) {
    memcpy(combined.heap->items + count, args, n * sizeof *args);
  }
  ZxRoots roots = {r->roots, &combined, 1};
  r->roots = &roots;
  ZxValue result =
      invoke_with_receiver(r, saved[0], saved[1], combined.heap->items, count + n);
  r->roots = roots.parent;
  return result;
}

/* NewPromiseCapability calls the supplied constructor with a fresh executor.
 * Keep the callbacks in traced slots, including across user constructor code. */
static ZxValue capture_resolvers(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t n) {
  ZxValue *pair = fn.heap->items;
  if (pair[0].type != ZX_VOID || pair[1].type != ZX_VOID) {
    property_error(r, "promise executor called twice");
  }
  if (n) {
    pair[0] = args[0];
  }
  if (n > 1) {
    pair[1] = args[1];
  }
  return zx_void();
}

static ZxValue promise_capability(ZxRuntime *r, ZxValue ctor) {
  ZxValue slots[] = {zx_void(), zx_void()};
  ZxValue live[] = {zx_native_closure(r, capture_resolvers, slots, 2), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue args[] = {ctor, zx_array(r, live, 1)};
  live[1] = zx_call(r, zx_builtin(r, ZX_BUILTIN_REFLECT_CONSTRUCT), args, 2);
  ZxValue *pair = live[0].heap->items;
  if (pair[0].type != ZX_FUNCTION || pair[1].type != ZX_FUNCTION) {
    property_error(r, "promise constructor did not provide resolvers");
  }
  ZxValue keys[] = {zx_utf8(r, "promise"), zx_utf8(r, "resolve"), zx_utf8(r, "reject")};
  ZxValue values[] = {live[1], pair[0], pair[1]};
  ZxValue result = zx_object(r, keys, values, 3);
  r->roots = roots.parent;
  return result;
}

#ifndef ZX_NO_ASYNC
static ZxValue promise_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue promise_element(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue promise_invoke(ZxRuntime *, ZxValue, ZxValue, const ZxValue *, size_t);
static ZxValue promise_static(ZxRuntime *, int, ZxValue, const ZxValue *, size_t);
#endif

static ZxValue numeric_member(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue numeric_dispatch(ZxRuntime *, ZxValue, ZxValue, const ZxValue *, size_t);
static ZxValue typed_static(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue typed_create(ZxRuntime *, int, int, ZxValue, const ZxValue *, size_t);
static ZxValue collection_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue collection_dispatch(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                   size_t);
static ZxValue date_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue date_dispatch(ZxRuntime *, ZxValue, ZxValue, const ZxValue *, size_t);

/* The intrinsic Function prototype is itself callable with an empty body.
 * Its own properties and parent live in the usual function field record. */
static ZxValue function_prototype_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                       size_t n) {
  (void)r;
  (void)fn;
  (void)args;
  (void)n;
  return zx_void();
}

static int async_function(ZxRuntime *r, ZxValue fn) {
  ZxValue raw =
      native_function_is(r, fn, call_wrapped_function) ? fn.heap->items[0] : fn;
  return raw.type == ZX_FUNCTION && raw.heap->builtin == ZX_HEAP_CLOSURE &&
         r->program.functions[raw.heap->function].result == ZX_RESULT_ASYNC;
}

static ZxValue function_has_instance(ZxRuntime *r, ZxValue receiver,
                                     const ZxValue *args, size_t n) {
  if (receiver.type != ZX_FUNCTION ||
      native_function_is(r, receiver, function_has_instance)) {
    return zx_boolean(0);
  }
  ZxValue value = n ? args[0] : zx_void();
  if (native_function_is(r, receiver, call_bound_function)) {
    ZxValue target = receiver.heap->items[0];
    ZxValue hook = zx_get(r, target, well_known_key(r, "hasInstance"));
    if (hook.type != ZX_VOID && hook.type != ZX_NULL) {
      return zx_boolean(zx_truth(invoke_with_receiver(r, hook, target, &value, 1)));
    }
    return function_has_instance(r, target, &value, 1);
  }
  if (!proxy_object(value)) {
    return zx_boolean(0);
  }
  ZxValue prototype = zx_get(r, receiver, zx_utf8(r, "prototype"));
  if (!proxy_object(prototype)) {
    property_error(r, "function prototype is not an object");
  }
  /* A prototype trap can run user code and return a fresh link in the chain. */
  ZxValue live[] = {value, prototype};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  do {
    live[0] = is_proxy(live[0])
                  ? proxy_reflect(r, ZX_BUILTIN_REFLECT_PROTOTYPE, live, 1)
                  : object_prototype(r, live[0]);
  } while (proxy_object(live[0]) && !equal(live[0], prototype));
  r->roots = roots.parent;
  return zx_boolean(equal(live[0], prototype));
}

static ZxValue function_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue get_descriptor(ZxRuntime *, ZxValue, ZxValue);
static ZxValue function_dispatch(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                 size_t);

static ZxValue collection_create(ZxRuntime *, int, ZxValue, const ZxValue *, size_t);
static ZxValue temporal_new(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static int is_constructor(ZxRuntime *, ZxValue);
static ZxValue argument_list(ZxRuntime *, ZxValue);
static ZxValue disposal_create(ZxRuntime *, int, ZxValue, ZxValue);
static ZxValue disposal_dispatch(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                 size_t);
static ZxValue disposal_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue invoke_with_context(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                                   const ZxValue *args, size_t n, ZxValue new_target) {
  if (native_function_is(r, fn, numeric_member)) {
    return numeric_dispatch(r, fn, receiver, args, n);
  }
  if (new_target.type != ZX_VOID && fn.heap->builtin >= ZX_BUILTIN_MAP &&
      fn.heap->builtin <= ZX_BUILTIN_FINALIZATION_REGISTRY) {
    return collection_create(r, fn.heap->builtin, parent_record(receiver), args, n);
  }
  if (new_target.type != ZX_VOID && fn.heap->builtin >= ZX_BUILTIN_DISPOSABLE_STACK &&
      fn.heap->builtin <= ZX_BUILTIN_ASYNC_DISPOSABLE_STACK) {
    return disposal_create(r, fn.heap->builtin == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK,
                           parent_record(receiver), zx_void());
  }
  if (native_function_is(r, fn, temporal_construct) && new_target.type != ZX_VOID) {
    return temporal_new(r, fn, args, n);
  }
  if (native_function_is(r, fn, shadow_constructor) && new_target.type != ZX_VOID) {
    return shadow_construct(r, receiver);
  }
  if (native_function_is(r, fn, shadow_method)) {
    return shadow_dispatch(r, fn, receiver, args, n);
  }
  if (native_function_is(r, fn, shadow_call)) {
    if (new_target.type != ZX_VOID) {
      property_error(r, "wrapped functions are not constructors");
    }
    return shadow_invoke(r, fn, receiver, args, n);
  }
  if (native_function_is(r, fn, function_has_instance)) {
    return function_has_instance(r, receiver, args, n);
  }
  if (native_function_is(r, fn, function_method)) {
    return function_dispatch(r, receiver, fn.heap->items[1], args, n);
  }
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_BUILTIN_DATE &&
      new_target.type == ZX_VOID) {
    return zx_call(r, zx_builtin(r, ZX_BUILTIN_DATE_STRING), args, n);
  }
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_BUILTIN_REGEXP &&
      new_target.type != ZX_VOID) {
    return regexp_construct(r, args, n);
  }
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_BUILTIN_ARRAY_FROM) {
    return array_from_constructor(r, receiver, args, n);
  }
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_BUILTIN_ARRAY_OF &&
      is_constructor(r, receiver) && receiver.heap->builtin != ZX_BUILTIN_ARRAY) {
    /* Array.of uses its constructor receiver and defines each element on the
     * resulting object, which may be an ordinary object from another realm. */
    ZxValue length = zx_number(n);
    ZxValue params[] = {receiver, zx_array(r, &length, 1)};
    ZxValue result = zx_call(r, zx_builtin(r, ZX_BUILTIN_REFLECT_CONSTRUCT), params, 2);
    ZxRoots roots = {r->roots, &result, 1};
    r->roots = &roots;
    for (size_t i = 0; i < n; i++) {
      create_array_element(r, result, i, args[i]);
    }
    zx_set(r, result, zx_utf8(r, "length"), length);
    r->roots = roots.parent;
    return result;
  }
  if (native_function_is(r, fn, promise_static_call)) {
    fn = fn.heap->items[0];
  }
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_BUILTIN_PROMISE_WITH_RESOLVERS) {
    return promise_capability(r, receiver);
  }
#ifndef ZX_NO_ASYNC
  if (native_function_is(r, fn, promise_constructor) && new_target.type != ZX_VOID) {
    return zx_promise_builtin(r, ZX_BUILTIN_PROMISE, args, n);
  }
  if (native_function_is(r, fn, promise_keyed)) {
    return promise_combine(r, (int)fn.heap->items[0].number, receiver,
                           n ? args[0] : zx_void(), 1);
  }
  if (native_function_is(r, fn, promise_method)) {
    return promise_invoke(r, fn.heap->items[0], receiver, args, n);
  }
  if (fn.type == ZX_FUNCTION &&
      (fn.heap->builtin == ZX_BUILTIN_PROMISE_RESOLVE ||
       fn.heap->builtin == ZX_BUILTIN_PROMISE_REJECT ||
       (fn.heap->builtin >= ZX_BUILTIN_PROMISE_ALL &&
        fn.heap->builtin <= ZX_BUILTIN_PROMISE_TRY)) &&
      !equal(receiver, zx_builtin(r, ZX_BUILTIN_PROMISE)) &&
      !(fn.heap->builtin == ZX_BUILTIN_PROMISE_TRY &&
        zx_intrinsic_promise_constructor(r, receiver))) {
    return promise_static(r, fn.heap->builtin, receiver, args, n);
  }
#endif
  if (is_proxy(fn)) {
    ZxValue params[] = {fn, receiver, zx_array(r, args, n)};
    return proxy_reflect(r, ZX_BUILTIN_REFLECT_APPLY, params, 3);
  }
  if (native_function_is(r, fn, typed_static)) {
    return typed_create(r, 0, (int)fn.heap->items[0].number, receiver, args, n);
  }
  if (native_function_is(r, fn, collection_method)) {
    return collection_dispatch(r, fn, receiver, args, n);
  }
  if (native_function_is(r, fn, disposal_method)) {
    return disposal_dispatch(r, fn, receiver, args, n);
  }
  if (native_function_is(r, fn, primitive_method)) {
    return primitive_dispatch(r, fn, receiver, args, n);
  }
  if (native_function_is(r, fn, error_stack_getter)) {
    return error_kind(receiver) ? raw_field(r, receiver, zx_utf8(r, "stack"))
                                : zx_void();
  }
  if (native_function_is(r, fn, error_string_method)) {
    if (!proxy_object(receiver)) {
      property_error(r, "invalid Error.toString receiver");
    }
    return error_text(r, receiver);
  }
  if (native_function_is(r, fn, prototype_accessor)) {
    return access_prototype(r, fn, receiver, args, n);
  }
  if (native_function_is(r, fn, species_getter)) {
    return receiver;
  }
  if (native_function_is(r, fn, object_method_call)) {
    return object_method_dispatch(r, receiver, fn.heap->items[1], args, n);
  }
  if (native_function_is(r, fn, iterator_call)) {
    return iterator_dispatch(r, receiver, fn.heap->items[0], args, n);
  }
  if (native_function_is(r, fn, iterator_constructor) && new_target.type != ZX_VOID &&
      !equal(fn, new_target)) {
    return receiver;
  }
  if (native_function_is(r, fn, bound_sequence_call)) {
    if (new_target.type != ZX_VOID) {
      property_error(r, "sequence methods are not constructors");
    }
    return call_sequence_method(r, fn, receiver, args, n);
  }
  if (native_function_is(r, fn, temporal_unbound)) {
    if (temporal_kind(receiver) != (int)fn.heap->items[0].number) {
      property_error(r, "incompatible Temporal receiver");
    }
    if (zx_truth(fn.heap->items[2])) {
      return temporal_field(r, receiver, fn.heap->items[1]);
    }
    ZxValue captured[] = {receiver, fn.heap->items[1]};
    return zx_call(r, zx_native_closure(r, temporal_method, captured, 2), args, n);
  }
  if (native_function_is(r, fn, regexp_call)) {
    ZxValue captured[] = {receiver, fn.heap->items[1]};
    return zx_call(r, zx_native_closure(r, regexp_call, captured, 2), args, n);
  }
  if (native_function_is(r, fn, date_method)) {
    return date_dispatch(r, receiver, fn.heap->items[0], args, n);
  }
  if (!native_function_is(r, fn, call_wrapped_function)) {
    return zx_call(r, fn, args, n);
  }
  return invoke_wrapped(r, fn, receiver, args, n, new_target);
}

static ZxValue invoke_with_receiver(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                                    const ZxValue *args, size_t n) {
  return invoke_with_context(r, fn, receiver, args, n, zx_void());
}

static ZxValue function_method(ZxRuntime *r, ZxValue method, const ZxValue *args,
                               size_t n) {
  return function_dispatch(r, method.heap->items[0], method.heap->items[1], args, n);
}

static ZxValue function_dispatch(ZxRuntime *r, ZxValue fn, ZxValue key,
                                 const ZxValue *args, size_t n) {
  if (fn.type != ZX_FUNCTION) {
    property_error(r, "Function method requires a callable receiver");
  }
  ZxValue receiver = n ? args[0] : zx_void();
  const ZxValue *params = n ? args + 1 : NULL;
  size_t count = n ? n - 1 : 0;
  if (named(key, "bind")) {
    ZxValue captures[] = {fn, receiver, zx_array(r, params, count)};
    ZxValue live[] = {zx_native_closure(r, call_bound_function, captures, 3),
                      zx_utf8(r, "length")};
    ZxRoots roots = {r->roots, live, 2};
    r->roots = &roots;
    /* Bind snapshots the target's own length, then reads its name. Both
     * operations can invoke guest accessors and terminate abruptly. */
    double arity = 0;
    if (get_descriptor(r, fn, live[1]).type != ZX_VOID) {
      ZxValue value = zx_get(r, fn, live[1]);
      if (value.type == ZX_NUMBER) {
        arity = fmax(0, trunc(value.number) - count);
      }
    }
    ZxValue name = zx_get(r, fn, zx_utf8(r, "name"));
    if (name.type != ZX_STRING) {
      name = zx_utf8(r, "");
    }
    ZxValue fields = function_fields(r, live[0], 1);
    builtin_field(r, fields, "length", zx_number(arity), PROP_CONFIG);
    builtin_field(r, fields, "name", zx_binary(r, 0, zx_utf8(r, "bound "), name),
                  PROP_CONFIG);
    r->roots = roots.parent;
    return live[0];
  }
  if (named(key, "toString")) {
    ZxValue name = zx_get(r, fn, zx_utf8(r, "name"));
    return zx_binary(r, 0, zx_binary(r, 0, zx_utf8(r, "function "), name),
                     zx_utf8(r, "() { [native code] }"));
  }
  if (named(key, "call")) {
    return invoke_with_receiver(r, fn, receiver, params, count);
  }
  if (!count || params[0].type == ZX_NULL || params[0].type == ZX_VOID) {
    return invoke_with_receiver(r, fn, receiver, NULL, 0);
  }
  ZxValue values = argument_list(r, params[0]);
  ZxRoots roots = {r->roots, &values, 1};
  r->roots = &roots;
  ZxValue result =
      invoke_with_receiver(r, fn, receiver, values.heap->items, values.heap->length);
  r->roots = roots.parent;
  return result;
}

/* Public method lengths are independent of the runtime's callback ABI. */
static unsigned static_method_length(int id) {
  switch (id) {
  case ZX_BUILTIN_OBJECT_DEFINE:
    return 3;
  case 10: /* Math.min */
  case 11: /* Math.max */
  case ZX_BUILTIN_OBJECT_ASSIGN:
  case ZX_BUILTIN_OBJECT_CREATE:
  case ZX_BUILTIN_OBJECT_DEFINE_MANY:
  case ZX_BUILTIN_OBJECT_DESCRIPTOR:
  case ZX_BUILTIN_OBJECT_GROUP_BY:
  case ZX_BUILTIN_OBJECT_HAS_OWN:
  case ZX_BUILTIN_OBJECT_IS:
  case ZX_BUILTIN_OBJECT_SET_PROTOTYPE:
    return 2;
  case ZX_BUILTIN_DATE_UTC:
    return 7;
  default:
    return zx_builtin_arity(id);
  }
}

/* Returns the length of PREFIX when NAME starts with it, otherwise zero. */
static size_t name_prefix(ZxValue name, const char *prefix) {
  size_t length = strlen(prefix);
  if (name.type != ZX_STRING || name.heap->length < length) {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    if (name.heap->text[i] != (unsigned char)prefix[i]) {
      return 0;
    }
  }
  return length;
}

/* Arrows and methods have no prototype. Their record name starts with
   "<lambda>", followed by the name inferred from the binding they initialize. */
static size_t lambda_marker(ZxValue name) {
  return name_prefix(name, "<lambda>");
}

static ZxValue function_member(ZxRuntime *r, ZxValue fn, ZxValue key) {
  if (named(key, "apply") || named(key, "call") || named(key, "bind") ||
      named(key, "toString")) {
    /* Resolve inherited methods through Function.prototype. */
    return zx_void();
  }
  if (named(key, "constructor")) {
    return zx_get(r, object_prototype(r, fn), key);
  }
  if (object_method_name(key)) {
    return object_member(r, fn, key);
  }
  if (named(key, "name") || named(key, "length")) {
    if (fn.heap->data) {
      return zx_void();
    }
#ifndef ZX_NO_ASYNC
    if (zx_promise_resolver(r, fn) || native_function_is(r, fn, promise_element)) {
      return named(key, "name") ? zx_utf8(r, "") : zx_number(1);
    }
    if (native_function_is(r, fn, capture_resolvers)) {
      return named(key, "name") ? zx_utf8(r, "") : zx_number(2);
    }
#endif
    if (native_function_is(r, fn, species_getter)) {
      return named(key, "name") ? zx_utf8(r, "get [Symbol.species]") : zx_number(0);
    }
    if (native_function_is(r, fn, math_sum_precise)) {
      return named(key, "name") ? zx_utf8(r, "sumPrecise") : zx_number(1);
    }
    if (fn.heap->builtin == ZX_BUILTIN_REVOCABLE) {
      return named(key, "name") ? zx_utf8(r, "revocable") : zx_number(2);
    }
    if (fn.heap->builtin == ZX_BUILTIN_IS_ERROR) {
      return named(key, "name") ? zx_utf8(r, "isError") : zx_number(1);
    }
    const StaticMethod *tables[] = {object_statics,   string_statics, array_statics,
                                    promise_statics,  date_statics,   number_statics,
                                    global_functions, math_statics};
    size_t counts[] = {sizeof object_statics / sizeof *object_statics,
                       sizeof string_statics / sizeof *string_statics,
                       sizeof array_statics / sizeof *array_statics,
                       sizeof promise_statics / sizeof *promise_statics,
                       sizeof date_statics / sizeof *date_statics,
                       sizeof number_statics / sizeof *number_statics,
                       sizeof global_functions / sizeof *global_functions,
                       sizeof math_statics / sizeof *math_statics};
    for (size_t t = 0; t < sizeof tables / sizeof *tables; t++) {
      for (size_t i = 0; i < counts[t]; i++) {
        if (fn.heap->builtin == tables[t][i].id) {
          return named(key, "name") ? zx_utf8(r, tables[t][i].name)
                                    : zx_number(static_method_length(fn.heap->builtin));
        }
      }
    }
  }
  if (named(key, "prototype") || named(key, "name") || named(key, "length")) {
    for (size_t i = 0; i < sizeof constructors / sizeof *constructors; i++) {
      if (fn.heap->builtin == constructors[i].id) {
        if (named(key, "length")) {
          int id = fn.heap->builtin;
          return zx_number(id == ZX_BUILTIN_DATE ? 7
                           : (id == ZX_BUILTIN_SYMBOL ||
                              (id >= ZX_BUILTIN_MAP && id <= ZX_BUILTIN_WEAK_SET) ||
                              id == ZX_BUILTIN_DISPOSABLE_STACK ||
                              id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK)
                               ? 0
                           : id == ZX_BUILTIN_SUPPRESSED_ERROR ? 3
                           : id == ZX_BUILTIN_REGEXP || id == ZX_BUILTIN_AGGREGATE_ERROR
                               ? 2
                               : 1);
        }
        ZxValue name = zx_utf8(r, constructors[i].name);
        return named(key, "name") ? name : intrinsic_prototype(r, name);
      }
    }
  }
  if (native_function_is(r, fn, bound_sequence_call)) {
    ZxValue method = fn.heap->items[1];
    if (named(key, "name")) {
      return method;
    }
    if (named(key, "length") && fn.heap->items[2].number == ZX_NUMBER) {
      return zx_number(!named(method, "valueOf") && !named(method, "toLocaleString"));
    }
    if (named(key, "length") && fn.heap->items[2].number == ZX_STRING) {
      for (size_t i = 0; i < sizeof zx_string_api / sizeof *zx_string_api; i++) {
        if (named(method, zx_string_api[i].name)) {
          if (named(method, "split") || named(method, "slice") ||
              named(method, "substr") || named(method, "substring")) {
            return zx_number(2);
          }
          return zx_number(named(method, "concat") ? 1 : zx_string_api[i].required);
        }
      }
    }
  }
  int wrapped = native_function_is(r, fn, call_wrapped_function);
  ZxValue raw = wrapped ? fn.heap->items[0] : fn;
  if (raw.heap->builtin != ZX_HEAP_CLOSURE) {
    return zx_void();
  }
  ZxFunction *body = &r->program.functions[raw.heap->function];
  if (named(key, "name")) {
    ZxValue name = r->program.strings[body->name];
    size_t marker = lambda_marker(name);
    if (marker) {
      return zx_string(r, name.heap->text + marker, name.heap->length - marker);
    }
    /* An anonymous class keeps only the private key the compiler gave it. */
    return name_prefix(name, "[[Class") ? zx_utf8(r, "") : name;
  }
  if (named(key, "length")) {
    return wrapped ? fn.heap->items[3] : zx_number(body->arity);
  }
  if (named(key, "prototype")) {
    if (lambda_marker(r->program.strings[body->name]) ||
        body->result == ZX_RESULT_ASYNC) {
      return zx_void();
    }
    if (!raw.heap->closure_prototype) {
      ZxValue constructor = zx_utf8(r, "constructor");
      ZxValue prototype = zx_object(r, &constructor, &fn, 1);
      save_state(r, prototype, constructor,
                 (PropertyState){.flags = PROP_WRITE | PROP_CONFIG});
      raw.heap->closure_prototype = prototype.heap;
    }
    return (ZxValue){ZX_OBJECT, .heap = raw.heap->closure_prototype};
  }
  return zx_void();
}
