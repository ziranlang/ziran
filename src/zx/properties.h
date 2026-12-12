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

static ZxValue object_prototype(ZxRuntime *, ZxValue);
static ZxValue object_member(ZxRuntime *, ZxValue, ZxValue);
static int object_method_name(ZxValue);
static int same_value(ZxValue, ZxValue);
static ZxValue property_key(ZxRuntime *, ZxValue);

static void property_error(ZxRuntime *r, const char *message) {
  ZxValue text = zx_utf8(r, message);
  zx_throw(r, error_new(r, ZX_BUILTIN_TYPE_ERROR, &text, 1));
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

static PropertyState property_state(ZxRuntime *r, ZxValue obj, ZxValue key) {
  ObjectIndex *info = obj.heap->data;
  ZxValue state = info ? raw_field(r, info->descriptors, key) : zx_void();
  if (state.type == ZX_ARRAY) {
    ZxValue *items = state.heap->items;
    return (PropertyState){(int)items[0].number, items[1], items[2]};
  }
  return (PropertyState){PROP_DEFAULT, zx_void(), zx_void()};
}

int zx_enumerable(ZxRuntime *r, ZxValue obj, ZxValue key) {
  return (property_state(r, obj, key).flags & PROP_ENUM) != 0;
}

static void save_state(ZxRuntime *r, ZxValue obj, ZxValue key, PropertyState state) {
  ObjectIndex *info = object_info(r, obj);
  if (info->descriptors.type == ZX_VOID) {
    info->descriptors = zx_object(r, NULL, NULL, 0);
  }
  ZxValue values[] = {zx_number(state.flags), state.get, state.set};
  zx_set(r, info->descriptors, key, zx_array(r, values, 3));
}

static ZxValue parent_record(ZxValue value) {
  ObjectIndex *info = value.heap->data;
  return info ? info->prototype : zx_void();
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
  for (ZxValue v = target; v.type == ZX_OBJECT; v = parent_record(v)) {
    if (object_key(r, v.heap, key, NULL) == v.heap->length) {
      continue;
    }
    PropertyState state = property_state(r, v, key);
    if (state.flags & PROP_ACCESSOR) {
      if (state.set.type == ZX_VOID) {
        return 0;
      }
      zx_call(r, state.set, &value, 1);
      return 1;
    }
    if (!(state.flags & PROP_WRITE)) {
      return 0;
    }
    break;
  }
  if (receiver.type != ZX_OBJECT) {
    return 0;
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

static ZxValue read_record(ZxRuntime *r, ZxValue v, ZxValue key) {
  ZxValue receiver = v;
  for (;;) {
    size_t index = object_key(r, v.heap, key, NULL);
    if (index < v.heap->length) {
      PropertyState state = property_state(r, v, key);
      if (state.flags & PROP_ACCESSOR) {
        return state.get.type == ZX_VOID ? zx_void() : zx_call(r, state.get, NULL, 0);
      }
      return v.heap->items[index];
    }
    if (v.heap->builtin == ZX_ARRAY_ITERATOR) {
      return iterator_access(r, v, key);
    }
    if (error_kind(v) && named(key, "toString")) {
      return zx_native_closure(r, error_string_method, &v, 1);
    }
    ZxValue parent = parent_record(v);
    if (parent.type == ZX_NULL ||
        (parent.type == ZX_VOID && v.heap->builtin == ZX_NULL_PROTOTYPE)) {
      return zx_void();
    }
    if (parent.type == ZX_VOID) {
      return object_member(r, receiver, key);
    }
    if (parent.type != ZX_OBJECT) {
      return zx_get(r, parent, key);
    }
    v = parent;
  }
}
