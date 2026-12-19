/* Ordinary data properties use the existing dense key/value storage. Allocate
 * a side table only for objects with custom attributes or a prototype. */
enum {
  PROP_WRITE = 1,
  PROP_ENUM = 2,
  PROP_CONFIG = 4,
  PROP_ACCESSOR = 8,
  PROP_DEFAULT = 7
};

typedef struct {
  int flags;
  ZxValue get, set;
} PropertyState;

static ZxValue invoke_with_receiver(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                    size_t);
/* Promise prototype methods retain the JavaScript receiver convention even
 * when reached through the portable Lua receiver-call builtin. */
#ifndef ZX_NO_ASYNC
static ZxValue promise_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);
#endif
static void initialize_prototype(ZxRuntime *, ZxValue, ZxValue);
static int native_function_is(ZxRuntime *, ZxValue, ZxNative);
static ZxValue property_storage(ZxRuntime *, ZxValue, int);
static int buffer_or_data_view(ZxValue);
static int numeric_record_property(ZxValue, ZxValue);
static int typed_array_object(ZxValue);
static int typed_index(ZxRuntime *, ZxValue, double *);
static int typed_array_valid_index(ZxValue, double);
static ZxValue buffer_get_as(ZxRuntime *, ZxValue, ZxValue, ZxValue);
static ZxValue function_fields(ZxRuntime *, ZxValue, int);
static ZxValue intrinsic_prototype(ZxRuntime *, ZxValue);
static ZxValue object_prototype(ZxRuntime *, ZxValue);
static int is_proxy(ZxValue);
static ZxValue proxy_reflect(ZxRuntime *, int, const ZxValue *, size_t);
static ZxValue array_parent(ZxRuntime *, ZxValue);
static ZxValue array_get_as(ZxRuntime *, ZxValue, ZxValue, ZxValue);
static int write_proxy_receiver(ZxRuntime *, ZxValue, ZxValue, ZxValue);
static ZxValue object_member(ZxRuntime *, ZxValue, ZxValue);
static ZxValue object_method_call(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue object_method_dispatch(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                      size_t);
static int array_write(ZxRuntime *, ZxValue, ZxValue, ZxValue);
static int array_own_index(ZxRuntime *, ZxValue, size_t);
static int store_array_index(ZxRuntime *, ZxValue, size_t, ZxValue);
static int object_method_name(ZxValue);
static int same_value(ZxValue, ZxValue);
static ZxValue property_key(ZxRuntime *, ZxValue);

static _Noreturn void property_error(ZxRuntime *r, const char *message) {
  zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, message);
}

static ObjectIndex *object_info(ZxRuntime *r, ZxValue object) {
  if (object.type != ZX_OBJECT) {
    property_error(r, "expected an ordinary object");
  }
  return object.heap->data ? object.heap->data
                           : rebuild_object_index(r, object.heap, object.heap->length);
}

static ZxValue raw_field(ZxRuntime *r, ZxValue obj, ZxValue key) {
  if (obj.type != ZX_OBJECT) {
    return zx_void();
  }
  size_t i = object_key(r, obj.heap, key, NULL);
  return i < obj.heap->length ? obj.heap->items[i] : zx_void();
}

/* The batch may read and write this slot without further property dispatch.
   Reject descriptors, inherited values and prototype assignment. A linear
   probe avoids building an index or allocating while resolving guards. */
ZxValue *zx_plain_field(ZxValue obj, ZxValue key) {
  if (obj.type != ZX_OBJECT || key.type != ZX_STRING || named(key, "__proto__")) {
    return NULL;
  }
  const ObjectIndex *info = obj.heap->data;
  if (info && info->descriptors.type != ZX_VOID) {
    return NULL;
  }
  for (size_t i = 0; i < obj.heap->length; ++i) {
    if (equal(obj.heap->keys[i], key)) {
      return obj.heap->items + i;
    }
  }
  return NULL;
}

static int own_field(ZxRuntime *r, ZxValue obj, ZxValue key) {
  return obj.type == ZX_OBJECT && object_key(r, obj.heap, key, NULL) < obj.heap->length;
}

static int proxy_object(ZxValue value) {
  return value.type == ZX_OBJECT || value.type == ZX_FUNCTION ||
         value.type == ZX_ARRAY ||
         (value.type == ZX_USERDATA && !zx_is_symbol(value) && !big_data(value));
}

/* Keep a missing default prototype implicit on the common record path. */
static ZxValue known_prototype(ZxRuntime *r, const char *name) {
  if (r->prototypes.type == ZX_OBJECT) {
    for (size_t i = 0; i < r->prototypes.heap->length; i++) {
      if (named(r->prototypes.heap->keys[i], name)) {
        return r->prototypes.heap->items[i];
      }
    }
  }
  return zx_void();
}

static ZxValue array_fields(ZxRuntime *r, ZxValue array, int create) {
  if (!array.heap->data && create) {
    array.heap->data = zx_object(r, NULL, NULL, 0).heap;
  }
  return array.heap->data ? (ZxValue){ZX_OBJECT, .heap = array.heap->data} : zx_void();
}

static ZxValue symbol_storage(ZxRuntime *r, ZxValue obj) {
  ZxValue fields =
      obj.type == ZX_ARRAY ? array_fields(r, obj, 0) : property_storage(r, obj, 0);
  return fields.type == ZX_OBJECT ? fields : obj;
}

static PropertyState property_state(ZxRuntime *r, ZxValue obj, ZxValue key) {
  int flags = PROP_DEFAULT;
  if (obj.type == ZX_ARRAY) {
    if (template_array(obj)) {
      size_t index;
      return (PropertyState){.flags = array_key(key, &index) ? PROP_ENUM : 0};
    }
    flags = named(key, "length") ? PROP_WRITE : PROP_DEFAULT;
    obj = array_fields(r, obj, 0);
  }
  ObjectIndex *info = obj.type == ZX_OBJECT ? obj.heap->data : NULL;
  ZxValue state = info ? raw_field(r, info->descriptors, key) : zx_void();
  if (state.type == ZX_ARRAY) {
    ZxValue *items = state.heap->items;
    return (PropertyState){(int)items[0].number, items[1], items[2]};
  }
  return (PropertyState){.flags = flags};
}

int zx_enumerable(ZxRuntime *r, ZxValue obj, ZxValue key) {
  return (property_state(r, obj, key).flags & PROP_ENUM) != 0;
}

static void put_field(ZxRuntime *, ZxValue, ZxValue, ZxValue);

static void save_state(ZxRuntime *r, ZxValue obj, ZxValue key, PropertyState state) {
  if (obj.type == ZX_ARRAY) {
    obj = array_fields(r, obj, 1);
  }
  ObjectIndex *info = object_info(r, obj);
  if (info->descriptors.type == ZX_VOID) {
    info->descriptors = zx_object(r, NULL, NULL, 0);
  }
  ZxValue values[] = {zx_number(state.flags), state.get, state.set};
  put_field(r, info->descriptors, key, zx_array(r, values, 3));
}

static ZxValue parent_record(ZxValue value) {
  ObjectIndex *info = value.heap->data;
  return info ? info->prototype : zx_void();
}

static ZxValue record_parent(ZxRuntime *r, ZxValue obj) {
  ZxValue parent = parent_record(obj);
  if (parent.type != ZX_VOID || obj.heap->builtin == ZX_NULL_PROTOTYPE) {
    return parent;
  }
  if (error_kind(obj)) {
    return object_prototype(r, obj);
  }
  parent = known_prototype(r, "Object");
  return equal(parent, obj) ? zx_void() : parent;
}

static void put_field(ZxRuntime *r, ZxValue v, ZxValue key, ZxValue value) {
  size_t *insertion = NULL;
  size_t index = object_key(r, v.heap, key, &insertion);
  if (index == v.heap->length) {
    zx_reserve_values(r, v.heap, index + 1);
    v.heap->keys[index] = key;
    v.heap->length++;
    if (insertion) {
      *insertion = index + 1;
    }
  }
  v.heap->items[index] = value;
}

static int record_write(ZxRuntime *r, ZxValue target, ZxValue key, ZxValue value,
                        ZxValue receiver) {
  if (named(key, "__proto__")) {
    intrinsic_prototype(r, zx_utf8(r, "Object"));
  }
  for (ZxValue v = target; proxy_object(v);) {
    if (is_proxy(v)) {
      ZxValue args[] = {v, key, value, receiver};
      return zx_truth(proxy_reflect(r, ZX_BUILTIN_REFLECT_SET, args, 4));
    }
    double numeric;
    if (typed_array_object(v) && typed_index(r, key, &numeric)) {
      if (equal(v, receiver)) {
        zx_set(r, v, key, value);
        return 1;
      }
      if (!typed_array_valid_index(v, numeric)) {
        return 1;
      }
      break;
    }
    ZxValue fields =
        v.type == ZX_ARRAY ? array_fields(r, v, 0) : property_storage(r, v, 0);
    size_t index;
    int indexed =
        v.type == ZX_ARRAY && array_key(key, &index) && array_own_index(r, v, index);
    if (!indexed && !own_field(r, fields, key)) {
      v = v.type == ZX_OBJECT  ? record_parent(r, v)
          : v.type == ZX_ARRAY ? array_parent(r, v)
                               : object_prototype(r, v);
      continue;
    }
    PropertyState state = property_state(r, indexed ? v : fields, key);
    if (state.flags & PROP_ACCESSOR) {
      if (state.set.type == ZX_VOID) {
        return 0;
      }
      invoke_with_receiver(r, state.set, receiver, &value, 1);
      return 1;
    }
    if (!(state.flags & PROP_WRITE)) {
      return 0;
    }
    break;
  }
  if (is_proxy(receiver)) {
    return write_proxy_receiver(r, receiver, key, value);
  }
  if (!proxy_object(receiver)) {
    return 0;
  }
  double numeric;
  if (typed_array_object(receiver) && typed_index(r, key, &numeric)) {
    if (!typed_array_valid_index(receiver, numeric)) {
      return 0;
    }
    zx_set(r, receiver, key, value);
    return 1;
  }
  if (receiver.type == ZX_ARRAY) {
    size_t index;
    if (array_key(key, &index)) {
      return store_array_index(r, receiver, index, value);
    }
    if (named(key, "length")) {
      return array_write(r, receiver, key, value);
    }
    receiver = array_fields(r, receiver, 1);
  } else if (receiver.type != ZX_OBJECT) {
    receiver = property_storage(r, receiver, 1);
    if (receiver.type != ZX_OBJECT) {
      return 0;
    }
  }
  ObjectIndex *info = receiver.heap->data;
  if (info) {
    int exists = object_key(r, receiver.heap, key, NULL) < receiver.heap->length;
    if (exists ? !(property_state(r, receiver, key).flags & PROP_WRITE) : info->fixed) {
      return 0;
    }
  }
  put_field(r, receiver, key, value);
  return 1;
}

static ZxValue read_record_as(ZxRuntime *r, ZxValue v, ZxValue key, ZxValue receiver) {
  for (;;) {
    size_t index = object_key(r, v.heap, key, NULL);
    if (index < v.heap->length) {
      ObjectIndex *info = v.heap->data;
      if (info && info->descriptors.type == ZX_OBJECT) {
        PropertyState state = property_state(r, v, key);
        if (state.flags & PROP_ACCESSOR) {
          return state.get.type == ZX_VOID
                     ? zx_void()
                     : invoke_with_receiver(r, state.get, receiver, NULL, 0);
        }
      }
      ZxValue value = v.heap->items[index];
      if (value.type == ZX_FUNCTION && !equal(v, receiver)) {
        if (native_function_is(r, value, bound_sequence_call)) {
          if (value.heap->items[2].number == ZX_ARRAY ||
              value.heap->items[2].number == ZX_NUMBER ||
              equal(value.heap->items[0], receiver)) {
            return value;
          }
          return sequence_member(r, (int)value.heap->items[2].number, receiver,
                                 value.heap->items[1]);
        }
        if (native_function_is(r, value, temporal_unbound) &&
            temporal_kind(receiver) == (int)value.heap->items[0].number) {
          ZxValue capture[] = {receiver, value.heap->items[1]};
          return zx_native_closure(r, temporal_method, capture, 2);
        }
        if (native_function_is(r, value, object_method_call)) {
          return object_member(r, receiver, value.heap->items[1]);
        }
      }
      return value;
    }
    if (named(key, "__proto__")) {
      intrinsic_prototype(r, zx_utf8(r, "Object"));
    }
    ZxValue parent = record_parent(r, v);
    if (is_proxy(parent)) {
      ZxValue args[] = {parent, key, receiver};
      return proxy_reflect(r, ZX_BUILTIN_REFLECT_GET, args, 3);
    }
    if (parent.type == ZX_NULL ||
        (parent.type == ZX_VOID && v.heap->builtin == ZX_NULL_PROTOTYPE)) {
      return zx_void();
    }
    if (parent.type == ZX_VOID) {
      return object_member(r, receiver, key);
    }
    if (parent.type == ZX_ARRAY) {
      return array_get_as(r, parent, key, receiver);
    }
    if (parent.type != ZX_OBJECT) {
      if (numeric_record_property(parent, key)) {
        return buffer_get_as(r, parent, key, receiver);
      }
      return zx_get(r, parent, key);
    }
    v = parent;
  }
}

static ZxValue read_record(ZxRuntime *r, ZxValue obj, ZxValue key) {
  return read_record_as(r, obj, key, obj);
}

static ZxValue well_known_key(ZxRuntime *r, const char *name) {
  ZxValue key = zx_utf8(r, name);
  return symbol_builtin(r, ZX_BUILTIN_WELL_KNOWN_SYMBOL, &key, 1);
}

/* OrdinaryToPrimitive only calls the two ordinary methods. Date's own
 * Symbol.toPrimitive must not re-enter the exotic conversion hook. */
static ZxValue primitive_from_methods(ZxRuntime *r, ZxValue value, int prefer_string) {
  ZxValue live[] = {value, zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  for (int i = 0; i < 2; i++) {
    live[1] = zx_get(r, value, zx_utf8(r, i == prefer_string ? "valueOf" : "toString"));
    if (live[1].type == ZX_FUNCTION) {
      ZxValue result = invoke_with_receiver(r, live[1], value, NULL, 0);
      if (!proxy_object(result)) {
        r->roots = roots.parent;
        return result;
      }
    }
  }
  property_error(r, "cannot convert object to primitive");
  return zx_void();
}

/* Coercion for property names, lengths and array offsets must call guest
 * methods with the original receiver. */
static ZxValue ordinary_primitive(ZxRuntime *r, ZxValue value, int prefer_string) {
  if (!proxy_object(value)) {
    return value;
  }
  ZxValue live[] = {value, zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  live[1] = zx_get(r, value, well_known_key(r, "toPrimitive"));
  if (live[1].type != ZX_VOID && live[1].type != ZX_NULL) {
    if (live[1].type != ZX_FUNCTION) {
      property_error(r, "non-callable primitive conversion");
    }
    ZxValue hint = zx_utf8(r, prefer_string < 0 ? "default"
                              : prefer_string   ? "string"
                                                : "number");
    ZxValue result = invoke_with_receiver(r, live[1], value, &hint, 1);
    if (proxy_object(result)) {
      property_error(r, "expected a primitive conversion result");
    }
    r->roots = roots.parent;
    return result;
  }
  r->roots = roots.parent;
  return primitive_from_methods(r, value, prefer_string > 0);
}

ZxValue zx_builtin_number(ZxRuntime *, const ZxValue *, size_t);

/* ECMAScript IsLooselyEqual. Objects only coerce when compared with a
 * primitive. Never round a BigInt operand to a double for comparison. */
static int loose_equal(ZxRuntime *r, ZxValue a, ZxValue b) {
  if (a.type == ZX_NULL || a.type == ZX_VOID || b.type == ZX_NULL ||
      b.type == ZX_VOID) {
    return (a.type == ZX_NULL || a.type == ZX_VOID) &&
           (b.type == ZX_NULL || b.type == ZX_VOID);
  }
  if (proxy_object(a) && proxy_object(b)) {
    return equal(a, b);
  }
  if (proxy_object(a)) {
    return loose_equal(r, ordinary_primitive(r, a, -1), b);
  }
  if (proxy_object(b)) {
    return loose_equal(r, a, ordinary_primitive(r, b, -1));
  }
  if (a.type == b.type) {
    return equal(a, b);
  }
  if (zx_is_symbol(a) || zx_is_symbol(b)) {
    return 0;
  }
  if (big_data(b)) {
    return loose_equal(r, b, a);
  }
  if (big_data(a)) {
    if (b.type == ZX_STRING) {
      BigInt *parsed = big_parse(b);
      int same = parsed && !big_compare(big_data(a), parsed);
      free(parsed);
      return same;
    }
    if (b.type == ZX_NUMBER && (!isfinite(b.number) || trunc(b.number) != b.number)) {
      return 0;
    }
    return equal(a, big_convert(r, b));
  }
  return zx_builtin_number(r, &a, 1).number == zx_builtin_number(r, &b, 1).number;
}

static double property_number(ZxRuntime *r, ZxValue value) {
  /* A Number is already primitive and cannot run a conversion hook. Preserve
     its bits, including signed zero and NaN, without invoking Number(). */
  if (value.type == ZX_NUMBER) {
    return value.number;
  }
  value = ordinary_primitive(r, value, 0);
  if (zx_is_symbol(value) || big_data(value)) {
    property_error(r, "invalid numeric conversion");
  }
  return zx_builtin_number(r, &value, 1).number;
}

static _Noreturn void numeric_range_error(ZxRuntime *r, const char *message) {
  zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, message);
}

/* ToBigInt rejects Numbers, unlike the explicit BigInt constructor. */
static ZxValue property_bigint(ZxRuntime *r, ZxValue value) {
  value = ordinary_primitive(r, value, 0);
  if (!big_data(value) && value.type != ZX_STRING && value.type != ZX_BOOLEAN) {
    property_error(r, "cannot convert value to BigInt");
  }
  return big_convert(r, value);
}

/* Dense slots stay in the array. Large gaps and the logical length beyond
 * the dense prefix use the same traced side record as named properties. */
static size_t array_length(ZxRuntime *r, ZxValue array) {
  if (array.heap->data) {
    ZxValue length = raw_field(r, array_fields(r, array, 0), zx_utf8(r, "length"));
    if (length.type == ZX_NUMBER) {
      return (size_t)length.number;
    }
  }
  return array.heap->length;
}

static int array_own_index(ZxRuntime *r, ZxValue array, size_t index) {
  if (index < array.heap->length) {
    return !is_hole(array.heap->items[index]);
  }
  return array.heap->data &&
         own_field(r, array_fields(r, array, 0), zx_text(r, zx_number(index)));
}

/* Function and array expando records already trace a prototype slot. Use
 * that slot to distinguish an explicit null prototype from the default. */
static ZxValue explicit_parent(ZxRuntime *r, ZxValue value) {
  ZxValue fields =
      value.type == ZX_ARRAY ? array_fields(r, value, 0) : function_fields(r, value, 0);
  if (fields.type == ZX_OBJECT && parent_record(fields).type != ZX_VOID) {
    return parent_record(fields);
  }
  if (value.type == ZX_ARRAY && value.heap->array_prototype) {
    return (ZxValue){ZX_OBJECT, .heap = value.heap->array_prototype};
  }
  return zx_void();
}

static ZxValue array_parent(ZxRuntime *r, ZxValue array) {
  ZxValue custom = explicit_parent(r, array);
  if (custom.type != ZX_VOID) {
    return custom;
  }
  ZxValue parent = known_prototype(r, "Array");
  return parent.type == ZX_ARRAY && !equal(parent, array)
             ? parent
             : known_prototype(r, "Object");
}

static ZxValue array_read_index(ZxRuntime *r, ZxValue array, size_t index,
                                ZxValue receiver) {
  if (array_own_index(r, array, index)) {
    if (array.heap->data) {
      ZxValue key = zx_text(r, zx_number(index));
      PropertyState state = property_state(r, array, key);
      if (state.flags & PROP_ACCESSOR) {
        return state.get.type == ZX_VOID
                   ? zx_void()
                   : invoke_with_receiver(r, state.get, receiver, NULL, 0);
      }
      if (index >= array.heap->length) {
        return raw_field(r, array_fields(r, array, 0), key);
      }
    }
    return array.heap->items[index];
  }
  ZxValue parent = array_parent(r, array);
  if (parent.type == ZX_ARRAY) {
    return array_read_index(r, parent, index, receiver);
  }
  return parent.type == ZX_OBJECT
             ? read_record_as(r, parent, zx_text(r, zx_number(index)), receiver)
             : zx_void();
}

static void put_array_index(ZxRuntime *r, ZxValue array, size_t index, ZxValue value) {
  ZxHeap *h = array.heap;
  if (index >= h->length) {
    size_t length = array_length(r, array);
    if (length > h->length || index - h->length > 4096) {
      ZxValue fields = array_fields(r, array, 1);
      put_field(r, fields, zx_text(r, zx_number(index)), value);
      if (index >= length) {
        put_field(r, fields, zx_utf8(r, "length"), zx_number(index + 1));
      }
      return;
    }
    zx_reserve_values(r, h, index + 1);
    while (h->length < index) {
      h->items[h->length++] = array_hole();
    }
    h->length = index + 1;
  }
  h->items[index] = value;
}

static int delete_array_index(ZxRuntime *r, ZxValue array, size_t index) {
  if (!array_own_index(r, array, index)) {
    return 1;
  }
  if (array.heap->data || template_array(array)) {
    ZxValue key = zx_text(r, zx_number(index));
    if (!(property_state(r, array, key).flags & PROP_CONFIG)) {
      return 0;
    }
    ZxValue fields = array_fields(r, array, 0);
    if (index >= array.heap->length) {
      zx_object_delete(r, fields, key);
    } else if (fields.heap->data) {
      ObjectIndex *info = fields.heap->data;
      if (info->descriptors.type == ZX_OBJECT) {
        zx_object_delete(r, info->descriptors, key);
      }
    }
  }
  if (index < array.heap->length) {
    array.heap->items[index] = array_hole();
  }
  return 1;
}

static size_t checked_array_length(ZxRuntime *r, ZxValue value) {
  /* ArraySetLength applies ToUint32 and then ToNumber separately. Either
   * conversion can run user code, including changing the length descriptor. */
  uint32_t length = uint32(property_number(r, value));
  double number = property_number(r, value);
  if ((double)length != number) {
    ZxValue message = zx_utf8(r, "invalid array length");
    zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &message, 1));
  }
  return length;
}

static int resize_array(ZxRuntime *r, ZxValue array, size_t requested) {
  size_t length = requested;
  ZxValue fields = array_fields(r, array, 0);
  if (fields.type == ZX_OBJECT && array_length(r, array) > array.heap->length) {
    /* Delete in descending index order, stopping at the first fixed slot. */
    ZxValue keys = zx_object_names(r, fields, 1);
    for (size_t i = keys.heap->length; i; i--) {
      size_t index;
      if (array_key(keys.heap->items[i - 1], &index) && index >= length &&
          !delete_array_index(r, array, index)) {
        length = index + 1;
        break;
      }
    }
  }
  while (array.heap->length > length) {
    if (!delete_array_index(r, array, array.heap->length - 1)) {
      length = array.heap->length;
      break;
    }
    array.heap->length--;
  }
  if (length > array.heap->length) {
    if (length - array.heap->length > 4096 ||
        array_length(r, array) > array.heap->length) {
      put_field(r, array_fields(r, array, 1), zx_utf8(r, "length"), zx_number(length));
      return length == requested;
    }
    zx_reserve_values(r, array.heap, length);
    while (array.heap->length < length) {
      array.heap->items[array.heap->length++] = array_hole();
    }
  }
  if (fields.type == ZX_OBJECT) {
    ZxValue key = zx_utf8(r, "length");
    if (own_field(r, fields, key)) {
      zx_object_delete(r, fields, key);
    }
  }
  return length == requested;
}

static int array_write(ZxRuntime *r, ZxValue array, ZxValue key, ZxValue value) {
  if (template_array(array)) {
    return 0;
  }
  size_t index;
  if (key.type != ZX_NUMBER && key.type != ZX_STRING && !zx_is_symbol(key)) {
    key = property_key(r, key);
  }
  if (!array_key(key, &index)) {
    key = property_key(r, key);
    if (named(key, "length")) {
      if (!(property_state(r, array, key).flags & PROP_WRITE)) {
        return 0;
      }
      size_t length = checked_array_length(r, value);
      if (!(property_state(r, array, key).flags & PROP_WRITE)) {
        return length == array_length(r, array);
      }
      return resize_array(r, array, length);
    }
    return record_write(r, array, key, value, array);
  }
  if (!array_own_index(r, array, index)) {
    ZxValue parent = array_parent(r, array);
    if (proxy_object(parent)) {
      return record_write(r, parent, zx_text(r, zx_number(index)), value, array);
    }
  }
  return store_array_index(r, array, index, value);
}

static int store_array_index(ZxRuntime *r, ZxValue array, size_t index, ZxValue value) {
  if (template_array(array)) {
    return 0;
  }
  if (array.heap->data) {
    ZxValue key = zx_text(r, zx_number(index));
    ZxValue fields = array_fields(r, array, 0);
    ObjectIndex *info = fields.heap->data;
    if (info && info->fixed && !array_own_index(r, array, index)) {
      return 0;
    }
    PropertyState state = property_state(r, array, key);
    if (state.flags & PROP_ACCESSOR) {
      if (state.set.type == ZX_VOID) {
        return 0;
      }
      invoke_with_receiver(r, state.set, array, &value, 1);
      return 1;
    }
    if (!(state.flags & PROP_WRITE) ||
        (index >= array_length(r, array) &&
         !(property_state(r, array, zx_utf8(r, "length")).flags & PROP_WRITE))) {
      return 0;
    }
  }
  put_array_index(r, array, index, value);
  return 1;
}
