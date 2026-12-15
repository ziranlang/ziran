/* Descriptor conversion and ordinary internal operations. The descriptors
 * exposed to user code are snapshots, never references to the side table. */
static ZxValue empty_function(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue standalone_function(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue abstract_typed_array(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "TypedArray is an abstract constructor");
  return zx_void();
}

static ZxValue construct_numeric(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t n) {
  int kind = (int)fn.heap->items[0].number;
  if (zx_buffer_or_data_view(kind)) {
    property_error(r, "buffer and DataView constructors require new");
  }
  ZxValue values[5] = {fn.heap->items[0], zx_number(ZX_TA_NEW)};
  size_t count = n > 3 ? 3 : n;
  for (size_t i = 0; i < count; i++) {
    values[i + 2] = args[i];
  }
  return numeric_constructor(r, values, count + 2);
}

static int has_field(ZxRuntime *r, ZxValue obj, const char *name) {
  return zx_has(r, obj, zx_utf8(r, name));
}

static ZxValue read_field(ZxRuntime *r, ZxValue obj, const char *name) {
  return zx_get(r, obj, zx_utf8(r, name));
}

static ZxValue constructor_prototype(ZxRuntime *r, ZxValue constructor) {
  ZxValue prototype = read_field(r, constructor, "prototype");
  if (prototype.type == ZX_VOID && constructor.heap->builtin == ZX_HEAP_CLOSURE &&
      !own_field(r, function_fields(r, constructor, 0), zx_utf8(r, "prototype"))) {
    prototype = zx_object(r, NULL, NULL, 0);
    builtin_field(r, prototype, "constructor", constructor, PROP_WRITE | PROP_CONFIG);
    builtin_field(r, function_fields(r, constructor, 1), "prototype", prototype,
                  PROP_WRITE);
  }
  return prototype;
}

static ZxValue constructor_realm_target(ZxRuntime *, ZxValue);

static ZxValue numeric_prototype(ZxRuntime *r, ZxValue constructor, int kind) {
  if (constructor.type == ZX_VOID) {
    return zx_void();
  }
  ZxValue proto = constructor_prototype(r, constructor);
  if (proxy_object(proto)) {
    return proto;
  }
  ZxValue realm = constructor_realm_target(r, constructor);
  if (native_function_is(r, realm, empty_function)) {
    return read_field(r, realm.heap->items[1], zx_view_names[kind]);
  }
  return zx_void();
}

static int extensible(ZxRuntime *r, ZxValue obj) {
  if (!proxy_object(obj) || template_array(obj)) {
    return 0;
  }
  if (is_proxy(obj)) {
    return zx_truth(proxy_reflect(r, ZX_BUILTIN_REFLECT_EXTENSIBLE, &obj, 1));
  }
  ZxValue fields =
      obj.type == ZX_ARRAY ? array_fields(r, obj, 0) : property_storage(r, obj, 0);
  ObjectIndex *info = fields.type == ZX_OBJECT ? fields.heap->data : NULL;
  return !info || !info->fixed;
}

static int prevent_extensions(ZxRuntime *r, ZxValue target) {
  if (!proxy_object(target) || template_array(target)) {
    return 1;
  }
  if (is_proxy(target)) {
    return zx_truth(proxy_reflect(r, ZX_BUILTIN_REFLECT_PREVENT, &target, 1));
  }
  NumericView *view = as_view(target);
  NumericBuffer *buffer = view ? as_buffer(view->buffer) : NULL;
  if (view && (view->tracking || (buffer && buffer->resizable && !buffer->shareable))) {
    return 0;
  }
  ZxValue fields = target.type == ZX_ARRAY ? array_fields(r, target, 1)
                                           : property_storage(r, target, 1);
  if (fields.type != ZX_OBJECT) {
    return 0;
  }
  object_info(r, fields)->fixed = 1;
  return 1;
}

static int set_parent(ZxRuntime *r, ZxValue obj, ZxValue parent) {
  if (parent.type != ZX_NULL && !proxy_object(parent)) {
    property_error(r, "invalid prototype");
  }
  if (equal(object_prototype(r, obj), parent)) {
    return 1;
  }
  if (!proxy_object(obj) || !extensible(r, obj) ||
      equal(obj, known_prototype(r, "Object"))) {
    return 0;
  }
  for (ZxValue v = parent; proxy_object(v) && !is_proxy(v);
       v = object_prototype(r, v)) {
    if (equal(obj, v)) {
      return 0;
    }
  }
  if (obj.type == ZX_USERDATA) {
    obj.heap->items[1] = parent;
    if (zx_is_promise(obj) && obj.heap->items[0].type == ZX_OBJECT) {
      object_info(r, obj.heap->items[0])->prototype = parent;
    }
  } else if (obj.type == ZX_FUNCTION) {
    object_info(r, function_fields(r, obj, 1))->prototype = parent;
  } else if (obj.type == ZX_ARRAY) {
    object_info(r, array_fields(r, obj, 1))->prototype = parent;
  } else {
    object_info(r, obj)->prototype = parent;
  }
  return 1;
}

static ZxValue property_storage(ZxRuntime *r, ZxValue target, int create) {
  if (target.type == ZX_FUNCTION) {
    /* Reflection must see the lazy own properties even on the first read. */
    return function_fields(r, target, 1);
  }
  if (zx_is_promise(target)) {
    ZxValue *fields = target.heap->items;
    if (fields->type == ZX_VOID && create) {
      *fields = zx_object(r, NULL, NULL, 0);
      object_info(r, *fields)->prototype = object_prototype(r, target);
    }
    return *fields;
  }
  ZxValue regexp = regexp_fields(target);
  if (regexp.type == ZX_OBJECT) {
    return regexp;
  }
  if (buffer_or_data_view(target)) {
    ZxValue *fields = target.heap->items;
    if (fields->type == ZX_VOID && create) {
      *fields = zx_object(r, NULL, NULL, 0);
    }
    return *fields;
  }
  if (zx_userdata_data(target, &date_class)) {
    ZxValue *fields = target.heap->items[0].heap->items;
    if (fields->type == ZX_VOID && create) {
      *fields = zx_object(r, NULL, NULL, 0);
      object_info(r, *fields)->prototype = intrinsic_prototype(r, zx_utf8(r, "Date"));
    }
    return *fields;
  }
  if (zx_collection_kind(target) || as_view(target)) {
    ZxValue *fields = &target.heap->items[2];
    if (fields->type == ZX_VOID && create) {
      *fields = zx_object(r, NULL, NULL, 0);
    }
    return *fields;
  }
  return target;
}

/* Inspect slots without running the property's getter. The same representation
 * drives both reflection and compatibility checks on redefinition. */
static int own_property(ZxRuntime *r, ZxValue target, ZxValue key, PropertyState *state,
                        ZxValue *value) {
  size_t index;
  if (target.type == ZX_ARRAY) {
    if (named(key, "length")) {
      *value = zx_number(array_length(r, target));
    } else if (array_key(key, &index) && index < target.heap->length) {
      *value = target.heap->items[index];
      if (is_hole(*value)) {
        *value = zx_void();
        return 0;
      }
    } else {
      ZxValue fields = array_fields(r, target, 0);
      if (!own_field(r, fields, key)) {
        return 0;
      }
      *value = raw_field(r, fields, key);
    }
    *state = property_state(r, target, key);
    return 1;
  }
  if (target.type == ZX_STRING) {
    if (named(key, "length")) {
      *value = zx_number(target.heap->length);
      return 1;
    }
    if (!array_key(key, &index) || index >= target.heap->length) {
      return 0;
    }
    state->flags = PROP_ENUM;
    *value = zx_get(r, target, zx_number(index));
    return 1;
  }
  NumericView *view = as_view(target);
  double numeric;
  if (view && typed_index(r, key, &numeric)) {
    if (!isfinite(numeric) || numeric < 0 || signbit(numeric) ||
        trunc(numeric) != numeric || numeric >= view->length) {
      return 0;
    }
    state->flags = PROP_DEFAULT;
    *value = view_read(view, (size_t)numeric);
    return 1;
  }
  ZxValue fields = property_storage(r, target, 0);
  if (own_field(r, fields, key)) {
    *state = property_state(r, fields, key);
    *value = raw_field(r, fields, key);
    return 1;
  }
  if (target.type == ZX_FUNCTION && named(key, "prototype")) {
    *value = function_member(r, target, key);
    state->flags = target.heap->builtin >= 0 ? 0 : PROP_WRITE;
    return value->type != ZX_VOID;
  }
  return 0;
}

static ZxValue get_descriptor(ZxRuntime *r, ZxValue target, ZxValue key) {
  if (target.type == ZX_VOID || target.type == ZX_NULL) {
    property_error(r, "expected a property target");
  }
  if (is_proxy(target)) {
    ZxValue args[] = {target, key};
    return proxy_reflect(r, ZX_BUILTIN_REFLECT_DESCRIPTOR, args, 2);
  }
  PropertyState state = {0};
  ZxValue value = zx_void();
  if (!own_property(r, target, key, &state, &value)) {
    return zx_void();
  }
  int accessor = state.flags & PROP_ACCESSOR;
  ZxValue keys[] = {zx_utf8(r, accessor ? "get" : "value"),
                    zx_utf8(r, accessor ? "set" : "writable"), zx_utf8(r, "enumerable"),
                    zx_utf8(r, "configurable")};
  ZxValue values[] = {accessor ? state.get : value,
                      accessor ? state.set : zx_boolean(!!(state.flags & PROP_WRITE)),
                      zx_boolean(!!(state.flags & PROP_ENUM)),
                      zx_boolean(!!(state.flags & PROP_CONFIG))};
  return zx_object(r, keys, values, 4);
}

/* ToPropertyDescriptor observes inherited fields in order. Use a private
 * null-prototype record to retain presence separately from undefined. */
static ZxValue convert_descriptor(ZxRuntime *r, ZxValue spec) {
  if (!proxy_object(spec)) {
    property_error(r, "expected a property descriptor object");
  }
  const char *const names[] = {"enumerable", "configurable", "value",
                               "writable",   "get",          "set"};
  ZxValue live[] = {spec, zx_object(r, NULL, NULL, 0), zx_void()};
  live[1].heap->builtin = ZX_NULL_PROTOTYPE;
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  int accessor = 0, data = 0;
  ZxValue fields =
      zx_userdata_data(spec, &date_class) ? property_storage(r, spec, 1) : spec;
  for (int i = 0; i < 6; i++) {
    live[2] = zx_utf8(r, names[i]);
    if (!zx_has(r, fields, live[2])) {
      continue;
    }
    ZxValue value = zx_get(r, spec, live[2]);
    if (i == 2 || i == 3) {
      data = 1;
    } else if (i >= 4) {
      accessor = 1;
      if (value.type != ZX_VOID && value.type != ZX_FUNCTION) {
        property_error(r, "expected an accessor function");
      }
    }
    if (i < 2 || i == 3) {
      value = zx_boolean(zx_truth(value));
    }
    put_field(r, live[1], live[2], value);
  }
  if (data && accessor) {
    property_error(r, "invalid mixed accessor and data descriptor");
  }
  r->roots = roots.parent;
  return live[1];
}

static int apply_descriptor(ZxRuntime *r, ZxValue target, ZxValue key, ZxValue spec) {
  if (is_proxy(target)) {
    ZxValue args[] = {target, key, spec};
    return zx_truth(proxy_reflect(r, ZX_BUILTIN_REFLECT_DEFINE, args, 3));
  }
  int data = has_field(r, spec, "value") || has_field(r, spec, "writable");
  int accessor = has_field(r, spec, "get") || has_field(r, spec, "set");
  NumericView *view = as_view(target);
  double numeric;
  if (view && typed_index(r, key, &numeric)) {
    if (!isfinite(numeric) || numeric < 0 || signbit(numeric) ||
        trunc(numeric) != numeric || numeric >= view->length || accessor ||
        (has_field(r, spec, "configurable") &&
         !zx_truth(read_field(r, spec, "configurable"))) ||
        (has_field(r, spec, "enumerable") &&
         !zx_truth(read_field(r, spec, "enumerable"))) ||
        (has_field(r, spec, "writable") &&
         !zx_truth(read_field(r, spec, "writable")))) {
      return 0;
    }
    if (has_field(r, spec, "value")) {
      view_write(view, (size_t)numeric, read_field(r, spec, "value"));
    }
    return 1;
  }
  int length = target.type == ZX_ARRAY && named(key, "length");
  if (length && has_field(r, spec, "value")) {
    size_t size = checked_array_length(r, read_field(r, spec, "value"));
    put_field(r, spec, zx_utf8(r, "value"), zx_number(size));
  }
  PropertyState old = {0};
  ZxValue previous = zx_void();
  int exists = own_property(r, target, key, &old, &previous);
  if (!exists && !extensible(r, target)) {
    return 0;
  }
  PropertyState state = old;
  ZxValue value = previous;
  if (data && (old.flags & PROP_ACCESSOR)) {
    state.flags &= ~PROP_ACCESSOR;
    state.get = state.set = zx_void();
  } else if (accessor) {
    state.flags = (state.flags & ~PROP_WRITE) | PROP_ACCESSOR;
    value = zx_void();
    if (has_field(r, spec, "get")) {
      state.get = read_field(r, spec, "get");
    }
    if (has_field(r, spec, "set")) {
      state.set = read_field(r, spec, "set");
    }
  }
  if (has_field(r, spec, "value")) {
    value = read_field(r, spec, "value");
  }
  const char *const attributes[] = {"writable", "enumerable", "configurable"};
  for (int i = 0; i < 3; i++) {
    if (has_field(r, spec, attributes[i])) {
      if (zx_truth(read_field(r, spec, attributes[i]))) {
        state.flags |= 1 << i;
      } else {
        state.flags &= ~(1 << i);
      }
    }
  }
  if (exists && !(old.flags & PROP_CONFIG)) {
    if ((state.flags ^ old.flags) & (PROP_ACCESSOR | PROP_ENUM | PROP_CONFIG)) {
      return 0;
    }
    if (old.flags & PROP_ACCESSOR) {
      if (!equal(state.get, old.get) || !equal(state.set, old.set)) {
        return 0;
      }
    } else if (!(old.flags & PROP_WRITE) &&
               ((state.flags & PROP_WRITE) || !same_value(value, previous))) {
      return 0;
    }
  }
  if (template_array(target)) {
    return 1;
  }
  if (target.type == ZX_ARRAY) {
    size_t index;
    if (length) {
      int ok = resize_array(r, target, (size_t)value.number);
      if (old.flags != state.flags) {
        save_state(r, target, key, state);
      }
      return ok;
    }
    if (array_key(key, &index)) {
      if (index >= array_length(r, target) &&
          !(property_state(r, target, zx_utf8(r, "length")).flags & PROP_WRITE)) {
        return 0;
      }
      put_array_index(r, target, index, value);
      save_state(r, target, key, state);
      return 1;
    }
    target = array_fields(r, target, 1);
  }
  target = property_storage(r, target, 1);
  if (target.type != ZX_OBJECT) {
    return 0;
  }
  put_field(r, target, key, value);
  save_state(r, target, key, state);
  return 1;
}

static int define_field(ZxRuntime *r, ZxValue target, ZxValue key, ZxValue spec) {
  if (!proxy_object(target)) {
    property_error(r, "expected a property target object");
  }
  ZxValue live[] = {target, key, spec};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  live[2] = convert_descriptor(r, spec);
  int ok = apply_descriptor(r, target, key, live[2]);
  r->roots = roots.parent;
  return ok;
}

static ZxValue all_keys(ZxRuntime *r, ZxValue target) {
  if (is_proxy(target)) {
    return proxy_reflect(r, ZX_BUILTIN_REFLECT_KEYS, &target, 1);
  }
  ZxValue keys = object_list(r, target, ZX_BUILTIN_OBJECT_NAMES);
  ZxValue symbols = own_symbols(r, symbol_storage(r, target));
  for (size_t i = 0; i < symbols.heap->length; i++) {
    put_array_index(r, keys, keys.heap->length, symbols.heap->items[i]);
  }
  return keys;
}

static ZxValue many_descriptors(ZxRuntime *r, ZxValue target, ZxValue source,
                                int define) {
  if (!proxy_object(target) || source.type == ZX_NULL || source.type == ZX_VOID) {
    property_error(r, "expected an object and properties");
  }
  ZxValue live[] = {target, source, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  live[2] = all_keys(r, source);
  size_t count = live[2].heap->length;
  if (define) {
    live[3] = heap(r, ZX_ARRAY, count);
  }
  for (size_t i = 0; i < count; i++) {
    ZxValue key = live[2].heap->items[i];
    ZxValue desc = get_descriptor(r, source, key);
    if (desc.type == ZX_VOID) {
      continue;
    }
    if (!define) {
      put_field(r, target, key, desc);
    } else if (zx_truth(read_field(r, desc, "enumerable"))) {
      live[3].heap->items[i] = convert_descriptor(r, zx_get(r, source, key));
    }
  }
  /* No property is defined until all conversions have succeeded. */
  for (size_t i = 0; define && i < count; i++) {
    ZxValue spec = live[3].heap->items[i];
    if (spec.type != ZX_VOID &&
        !apply_descriptor(r, target, live[2].heap->items[i], spec)) {
      property_error(r, "cannot define property");
    }
  }
  r->roots = roots.parent;
  return target;
}

/* SetIntegrityLevel and TestIntegrityLevel must observe the same internal
 * methods as Reflect. In particular a proxy sees only the attributes being
 * changed, and sealing does not request a descriptor before defining it. */
static int integrity_level(ZxRuntime *r, ZxValue obj, int freeze, int change) {
  if (!proxy_object(obj) || template_array(obj)) {
    return 1;
  }
  if (change ? !prevent_extensions(r, obj) : extensible(r, obj)) {
    return 0;
  }
  ZxValue live[] = {all_keys(r, obj), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  int ok = 1;
  for (size_t i = 0; ok && i < live[0].heap->length; i++) {
    ZxValue key = live[0].heap->items[i];
    if (freeze || !change) {
      live[1] = get_descriptor(r, obj, key);
      if (live[1].type == ZX_VOID) {
        continue;
      }
    }
    int data = freeze && own_field(r, live[1], zx_utf8(r, "writable"));
    if (!change) {
      ok = !zx_truth(read_field(r, live[1], "configurable")) &&
           !(data && zx_truth(read_field(r, live[1], "writable")));
      continue;
    }
    live[2] = zx_object(r, NULL, NULL, 0);
    live[2].heap->builtin = ZX_NULL_PROTOTYPE;
    put_field(r, live[2], zx_utf8(r, "configurable"), zx_boolean(0));
    if (data) {
      put_field(r, live[2], zx_utf8(r, "writable"), zx_boolean(0));
    }
    ok = apply_descriptor(r, obj, key, live[2]);
  }
  r->roots = roots.parent;
  return ok;
}

static ZxValue object_tag(ZxRuntime *r, ZxValue target) {
  if (target.type == ZX_VOID || target.type == ZX_NULL) {
    return zx_utf8(r, target.type == ZX_VOID ? "[object Undefined]" : "[object Null]");
  }
  ZxValue primitive = target;
  if (target.type == ZX_OBJECT && target.heap->data) {
    primitive = ((ObjectIndex *)target.heap->data)->boxed;
  }
  const char *tag = regexp_fields(target).type == ZX_OBJECT ? "RegExp"
                    : is_array_object(r, target)            ? "Array"
                    : target.type == ZX_FUNCTION            ? "Function"
                    : primitive.type == ZX_STRING           ? "String"
                    : primitive.type == ZX_BOOLEAN          ? "Boolean"
                    : primitive.type == ZX_NUMBER           ? "Number"
                    : error_kind(target)                    ? "Error"
                    : zx_userdata_data(target, &date_class) ? "Date"
                                                            : "Object";
  ZxValue obj = proxy_object(target) ? target : object_prototype(r, target);
  ZxValue custom = zx_get(r, obj, well_known_key(r, "toStringTag"));
  if (custom.type != ZX_STRING) {
    custom = zx_utf8(r, tag);
  }
  return zx_binary(r, 0, zx_binary(r, 0, zx_utf8(r, "[object "), custom),
                   zx_utf8(r, "]"));
}

static ZxValue object_method_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t n) {
  return object_method_dispatch(r, zx_void(), fn.heap->items[1], args, n);
}

static ZxValue object_method_dispatch(ZxRuntime *r, ZxValue target, ZxValue name,
                                      const ZxValue *args, size_t n) {
  ZxValue arg = n ? args[0] : zx_void();
  if (named(name, "isPrototypeOf")) {
    if (!proxy_object(arg)) {
      return zx_boolean(0);
    }
    if (target.type == ZX_VOID || target.type == ZX_NULL) {
      property_error(r, "invalid isPrototypeOf receiver");
    }
    while (proxy_object(arg)) {
      arg = reflection_builtin(r, ZX_BUILTIN_REFLECT_PROTOTYPE, &arg, 1);
      if (equal(target, arg)) {
        return zx_boolean(1);
      }
    }
    return zx_boolean(0);
  }
  if (named(name, "__defineGetter__") || named(name, "__defineSetter__")) {
    if (target.type == ZX_VOID || target.type == ZX_NULL) {
      property_error(r, "invalid accessor definition receiver");
    }
    ZxValue live[] = {reflection_builtin(r, ZX_BUILTIN_OBJECT, &target, 1), zx_void(),
                      zx_void()};
    ZxRoots roots = {r->roots, live, 3};
    r->roots = &roots;
    ZxValue callback = n > 1 ? args[1] : zx_void();
    if (callback.type != ZX_FUNCTION) {
      property_error(r, "accessor must be callable");
    }
    live[1] = property_key(r, arg);
    ZxValue keys[] = {zx_utf8(r, named(name, "__defineGetter__") ? "get" : "set"),
                      zx_utf8(r, "enumerable"), zx_utf8(r, "configurable")};
    ZxValue values[] = {callback, zx_boolean(1), zx_boolean(1)};
    live[2] = zx_object(r, keys, values, 3);
    live[2].heap->builtin = ZX_NULL_PROTOTYPE;
    if (!apply_descriptor(r, live[0], live[1], live[2])) {
      property_error(r, "cannot define accessor");
    }
    r->roots = roots.parent;
    return zx_void();
  }
  if (named(name, "__lookupGetter__") || named(name, "__lookupSetter__")) {
    if (target.type == ZX_NULL || target.type == ZX_VOID) {
      property_error(r, "invalid accessor lookup receiver");
    }
    ZxValue key = property_key(r, arg);
    ZxRoots roots = {r->roots, &key, 1};
    r->roots = &roots;
    ZxValue result = zx_void();
    while (target.type != ZX_NULL) {
      ZxValue desc = get_descriptor(r, target, key);
      if (desc.type != ZX_VOID) {
        result = raw_field(r, desc,
                           zx_utf8(r, named(name, "__lookupGetter__") ? "get" : "set"));
        break;
      }
      target = proxy_object(target)
                   ? reflection_builtin(r, ZX_BUILTIN_REFLECT_PROTOTYPE, &target, 1)
                   : object_prototype(r, target);
    }
    r->roots = roots.parent;
    return result;
  }
  if (named(name, "hasOwnProperty") || named(name, "propertyIsEnumerable")) {
    ZxValue key = property_key(r, arg), desc = get_descriptor(r, target, key);
    return zx_boolean(
        desc.type != ZX_VOID &&
        (named(name, "hasOwnProperty") || zx_truth(read_field(r, desc, "enumerable"))));
  }
  if (named(name, "valueOf")) {
    if (target.type == ZX_VOID || target.type == ZX_NULL) {
      property_error(r, "invalid valueOf receiver");
    }
    return reflection_builtin(r, ZX_BUILTIN_OBJECT, &target, 1);
  }
  if (named(name, "toLocaleString")) {
    if (target.type == ZX_VOID || target.type == ZX_NULL) {
      property_error(r, "invalid toLocaleString receiver");
    }
    ZxValue method = zx_get(r, target, zx_utf8(r, "toString"));
    if (method.type != ZX_FUNCTION) {
      property_error(r, "toString must be callable");
    }
    return invoke_with_receiver(r, method, target, NULL, 0);
  }
  return object_tag(r, target);
}

static int object_method_name(ZxValue key) {
  return named(key, "__defineGetter__") || named(key, "__defineSetter__") ||
         named(key, "__lookupGetter__") || named(key, "__lookupSetter__") ||
         named(key, "hasOwnProperty") || named(key, "propertyIsEnumerable") ||
         named(key, "isPrototypeOf") || named(key, "valueOf") ||
         named(key, "toString") || named(key, "toLocaleString");
}

static ZxValue object_member(ZxRuntime *r, ZxValue obj, ZxValue key) {
  if (named(key, "constructor")) {
    return zx_builtin(r, ZX_BUILTIN_OBJECT);
  }
  if (!object_method_name(key)) {
    return zx_void();
  }
  (void)obj;
  return raw_field(r, intrinsic_prototype(r, zx_utf8(r, "Object")), key);
}

static const char *const reflect_names[] = {"get",
                                            "set",
                                            "has",
                                            "getOwnPropertyDescriptor",
                                            "ownKeys",
                                            "defineProperty",
                                            "deleteProperty",
                                            "getPrototypeOf",
                                            "setPrototypeOf",
                                            "isExtensible",
                                            "preventExtensions",
                                            "apply"};

static void reflect_namespace(ZxRuntime *r, ZxValue object) {
  const int attributes = PROP_WRITE | PROP_CONFIG;
  for (int id = ZX_BUILTIN_REFLECT_GET; id <= ZX_BUILTIN_REFLECT_APPLY; id++) {
    builtin_field(r, object, reflect_names[id - ZX_BUILTIN_REFLECT_GET],
                  zx_builtin(r, id), attributes);
  }
  builtin_field(r, object, "construct", zx_builtin(r, ZX_BUILTIN_REFLECT_CONSTRUCT),
                attributes);
}

static ZxValue reflect_operation(ZxRuntime *, int, const ZxValue *, size_t);
static ZxValue dynamic_function_constructor(ZxRuntime *, ZxValue, const ZxValue *,
                                            size_t);
#if defined(ZX_ICU_ZONE) && U_ICU_VERSION_MAJOR_NUM >= 74
static ZxValue intl_construct(ZxRuntime *, ZxValue, const ZxValue *, size_t);
#endif
#include "proxy.h"

/* GetFunctionRealm follows bound and proxy targets only when the prototype
 * is not an object. Reading prototype may itself have revoked the proxy. */
static ZxValue constructor_realm_target(ZxRuntime *r, ZxValue constructor) {
  for (;;) {
    ProxyData *proxy = proxy_data(constructor);
    if (proxy) {
      if (proxy->target.type == ZX_VOID) {
        property_error(r, "operation on a revoked proxy");
      }
      constructor = proxy->target;
    } else if (native_function_is(r, constructor, call_bound_function)) {
      constructor = constructor.heap->items[0];
    } else {
      return constructor;
    }
  }
}

/* [[Construct]] is independent of public name, prototype and proxy traps. */
static int is_constructor(ZxRuntime *r, ZxValue fn) {
  while (native_function_is(r, fn, call_bound_function) ||
         native_function_is(r, fn, call_wrapped_function)) {
    fn = fn.heap->items[0];
  }
  if (fn.type != ZX_FUNCTION) {
    return 0;
  }
  int id = fn.heap->builtin;
  if (id == ZX_HEAP_CLOSURE) {
    ZxFunction *body = &r->program.functions[fn.heap->function];
    return body->result != ZX_RESULT_ASYNC &&
           !lambda_marker(r->program.strings[body->name]);
  }
  if (id != ZX_HEAP_NATIVE) {
    for (size_t i = 0; i < sizeof constructors / sizeof *constructors; i++) {
      if (constructors[i].id == id) {
        return 1;
      }
    }
    return id == ZX_BUILTIN_PROXY || id == ZX_BUILTIN_DOM_PARSER;
  }
  ProxyData *proxy = proxy_data(fn);
  if (proxy) {
    return proxy->constructible;
  }
  if (fn.heap->function >= r->native_count) {
    return 0;
  }
  ZxNative entry = r->natives[fn.heap->function].function;
#if defined(ZX_ICU_ZONE) && U_ICU_VERSION_MAJOR_NUM >= 74
  if (entry == intl_construct) {
    return 1;
  }
#endif
  return entry == proxy_constructor || entry == promise_constructor ||
         entry == construct_numeric || entry == abstract_typed_array ||
         entry == empty_function || entry == standalone_function ||
         entry == dynamic_function_constructor || entry == r->function_constructor ||
         entry == iterator_constructor || entry == shadow_constructor ||
         entry == temporal_construct ||
         (r->host_constructor && r->host_constructor(entry));
}

/* CreateListFromArrayLike snapshots the length once and performs Get for
 * every index. Even a real array may have holes, accessors or inherited data. */
static ZxValue argument_list(ZxRuntime *r, ZxValue source) {
  if (!proxy_object(source)) {
    property_error(r, "expected an array-like argument list");
  }
  size_t length = array_like_length(r, source);
  /* Bound scratch space for sparse and synthetic lists. Read the prefix
   * before reporting overflow so a throwing getter wins. Dense input already
   * has storage for every argument and need not be artificially shortened. */
  size_t limit =
      source.type == ZX_ARRAY && source.heap->length == length ? length : 128 * 1024;
  ZxValue values = heap(r, ZX_ARRAY, length < limit ? length : limit);
  ZxRoots roots = {r->roots, &values, 1};
  r->roots = &roots;
  for (size_t i = 0; i < values.heap->length; i++) {
    values.heap->items[i] = array_like_item(r, source, i);
  }
  if (length > limit) {
    numeric_range_error(r, "too many applied arguments");
  }
  r->roots = roots.parent;
  return values;
}

static ZxValue reflection_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  if (id != ZX_BUILTIN_REFLECT_CONSTRUCT && id != ZX_BUILTIN_REFLECT_APPLY) {
    return reflect_operation(r, id, args, n);
  }
  int construct = id == ZX_BUILTIN_REFLECT_CONSTRUCT;
  ZxValue target = n ? args[0] : zx_void();
  ZxValue third = n > 2 ? args[2] : construct ? target : zx_void();
  if (construct) {
    if (!is_constructor(r, target) || !is_constructor(r, third)) {
      property_error(r, "expected a constructor");
    }
  } else if (target.type != ZX_FUNCTION) {
    property_error(r, "expected a callable target");
  }
  /* Validate both functions before touching the list, and materialize it
   * before asking a proxy handler for its apply or construct trap. */
  ZxValue call[] = {target, n > 1 ? args[1] : zx_void(), third};
  ZxRoots roots = {r->roots, call, 3};
  r->roots = &roots;
  size_t index = construct ? 1 : 2;
  call[index] = argument_list(r, call[index]);
  ZxValue result = reflect_operation(r, id, call, 3);
  r->roots = roots.parent;
  return result;
}

static ZxValue reflect_operation(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  ZxValue target = n ? args[0] : zx_void(), arg = n > 1 ? args[1] : zx_void(),
          third = n > 2 ? args[2] : zx_void();
  if (id == ZX_BUILTIN_OBJECT) {
    if (target.type == ZX_OBJECT || target.type == ZX_ARRAY ||
        target.type == ZX_FUNCTION ||
        (target.type == ZX_USERDATA && !zx_is_symbol(target) && !big_data(target))) {
      return target;
    }
    ZxValue result = zx_object(r, NULL, NULL, 0);
    if (target.type != ZX_VOID && target.type != ZX_NULL) {
      ObjectIndex *info = object_info(r, result);
      info->boxed = target;
      info->prototype = object_prototype(r, target);
      if (target.type == ZX_STRING) {
        builtin_field(r, result, "length", zx_number(target.heap->length), 0);
        for (size_t i = 0; i < target.heap->length; i++) {
          ZxValue key = zx_text(r, zx_number(i));
          put_field(r, result, key, zx_string(r, target.heap->text + i, 1));
          save_state(r, result, key, (PropertyState){.flags = PROP_ENUM});
        }
      }
    }
    return result;
  }
  int reflect = id >= ZX_BUILTIN_REFLECT_GET && id <= ZX_BUILTIN_REFLECT_APPLY;
  if (proxy_data(target)) {
    if ((reflect && id != ZX_BUILTIN_REFLECT_DEFINE) ||
        id == ZX_BUILTIN_REFLECT_CONSTRUCT) {
      return proxy_reflect(r, id, args, n);
    }
    if (id == ZX_BUILTIN_OBJECT_DESCRIPTOR) {
      return proxy_reflect(r, ZX_BUILTIN_REFLECT_DESCRIPTOR, args, n);
    }
    if (id == ZX_BUILTIN_OBJECT_EXTENSIBLE) {
      return proxy_reflect(r, ZX_BUILTIN_REFLECT_EXTENSIBLE, args, n);
    }
    if (id == ZX_BUILTIN_OBJECT_PREVENT || id == ZX_BUILTIN_OBJECT_SET_PROTOTYPE ||
        id == ZX_BUILTIN_DELETE) {
      int trap = id == ZX_BUILTIN_OBJECT_PREVENT ? ZX_BUILTIN_REFLECT_PREVENT
                 : id == ZX_BUILTIN_DELETE       ? ZX_BUILTIN_REFLECT_DELETE
                                                 : ZX_BUILTIN_REFLECT_SET_PROTOTYPE;
      if (!zx_truth(proxy_reflect(r, trap, args, n))) {
        property_error(r, "proxy rejected operation");
      }
      return id == ZX_BUILTIN_DELETE ? zx_boolean(1) : target;
    }
  }
  if (reflect && !proxy_object(target)) {
    property_error(r, "Reflect requires an object");
  }
  if (target.type == ZX_USERDATA &&
      (!strcmp(target.heap->userdata_class->name, "Window") ||
       !strcmp(target.heap->userdata_class->name, "Location")) &&
      (reflect || id == ZX_BUILTIN_OBJECT_DESCRIPTOR)) {
    const char *method = reflect ? reflect_names[id - ZX_BUILTIN_REFLECT_GET]
                                 : "getOwnPropertyDescriptor";
    ZxValue doc = zx_call(r, zx_builtin(r, ZX_BUILTIN_DOCUMENT), NULL, 0);
    ZxValue api = read_field(r, read_field(r, doc, "defaultView"), "Reflect");
    return zx_call(r, read_field(r, api, method), args, n);
  }
  switch (id) {
  case ZX_BUILTIN_OBJECT_DESCRIPTOR:
  case ZX_BUILTIN_REFLECT_DESCRIPTOR:
    return get_descriptor(r, target, property_key(r, arg));
  case ZX_BUILTIN_OBJECT_DESCRIPTORS:
    return many_descriptors(r, zx_object(r, NULL, NULL, 0), target, 0);
  case ZX_BUILTIN_OBJECT_CREATE: {
    ZxValue result = zx_object(r, NULL, NULL, 0);
    if (!set_parent(r, result, target)) {
      property_error(r, "invalid object prototype");
    }
    return arg.type == ZX_VOID ? result : many_descriptors(r, result, arg, 1);
  }
  case ZX_BUILTIN_OBJECT_DEFINE:
  case ZX_BUILTIN_REFLECT_DEFINE: {
    int ok = define_field(r, target, property_key(r, arg), third);
    if (reflect) {
      return zx_boolean(ok);
    }
    if (!ok) {
      property_error(r, "cannot redefine property");
    }
    return target;
  }
  case ZX_BUILTIN_OBJECT_DEFINE_MANY:
    return many_descriptors(r, target, arg, 1);
  case ZX_BUILTIN_OBJECT_FREEZE:
  case ZX_BUILTIN_OBJECT_SEAL:
    if (!integrity_level(r, target, id == ZX_BUILTIN_OBJECT_FREEZE, 1)) {
      property_error(r, "cannot set object integrity level");
    }
    return target;
  case ZX_BUILTIN_OBJECT_PREVENT:
  case ZX_BUILTIN_REFLECT_PREVENT:
    if (!prevent_extensions(r, target)) {
      if (reflect) {
        return zx_boolean(0);
      }
      property_error(r, "cannot prevent extensions");
    }
    return reflect ? zx_boolean(1) : target;
  case ZX_BUILTIN_OBJECT_EXTENSIBLE:
  case ZX_BUILTIN_REFLECT_EXTENSIBLE:
    return zx_boolean(extensible(r, target));
  case ZX_BUILTIN_OBJECT_FROZEN:
  case ZX_BUILTIN_OBJECT_SEALED:
    return zx_boolean(integrity_level(r, target, id == ZX_BUILTIN_OBJECT_FROZEN, 0));
  case ZX_BUILTIN_REFLECT_PROTOTYPE:
    return object_prototype(r, target);
  case ZX_BUILTIN_OBJECT_SET_PROTOTYPE:
  case ZX_BUILTIN_REFLECT_SET_PROTOTYPE: {
    if (!reflect && !proxy_object(target)) {
      if (target.type == ZX_NULL || target.type == ZX_VOID ||
          (arg.type != ZX_NULL && !proxy_object(arg))) {
        property_error(r, "invalid prototype or receiver");
      }
      return target;
    }
    int ok = set_parent(r, target, arg);
    if (reflect) {
      return zx_boolean(ok);
    }
    if (!ok) {
      property_error(r, "cannot change prototype");
    }
    return target;
  }
  case ZX_BUILTIN_REFLECT_GET: {
    ZxValue key = property_key(r, arg), receiver = n > 2 ? third : target;
    if (target.type == ZX_ARRAY) {
      return array_get_as(r, target, key, receiver);
    }
    if (target.type == ZX_FUNCTION) {
      return function_get_as(r, target, key, receiver);
    }
    if (numeric_record_property(target, key)) {
      return buffer_get_as(r, target, key, receiver);
    }
    if (as_view(target)) {
      ZxValue fields = property_storage(r, target, 0);
      if (own_field(r, fields, key)) {
        return read_record_as(r, fields, key, receiver);
      }
    }
    if (zx_collection_kind(target)) {
      ZxValue fields = property_storage(r, target, 0);
      if (own_field(r, fields, key)) {
        return read_record_as(r, fields, key, receiver);
      }
      ZxValue proto = object_prototype(r, target);
      return proto.type == ZX_OBJECT ? read_record_as(r, proto, key, receiver)
                                     : zx_get(r, target, key);
    }
    ZxValue regexp = regexp_fields(target);
    if (regexp.type == ZX_OBJECT) {
      return read_record_as(r, regexp, key, receiver);
    }
    if (target.type == ZX_OBJECT) {
      /* A data property's identity is independent of the supplied receiver. */
      if (own_field(r, target, key) &&
          !(property_state(r, target, key).flags & PROP_ACCESSOR)) {
        return raw_field(r, target, key);
      }
      return read_record_as(r, target, key, receiver);
    }
    return zx_get(r, target, key);
  }
  case ZX_BUILTIN_REFLECT_SET: {
    ZxValue key = property_key(r, arg);
    if (regexp_fields(target).type == ZX_OBJECT) {
      return zx_boolean(record_write(r, target, key, third, n > 3 ? args[3] : target));
    }
    if (as_view(target)) {
      return zx_boolean(record_write(r, target, key, third, n > 3 ? args[3] : target));
    }
    if (target.type == ZX_OBJECT || target.type == ZX_FUNCTION ||
        buffer_or_data_view(target) || zx_collection_kind(target)) {
      return zx_boolean(record_write(r, target, key, third, n > 3 ? args[3] : target));
    }
    if (target.type == ZX_ARRAY) {
      return zx_boolean(array_write(r, target, key, third));
    }
    zx_set(r, target, key, third);
    return zx_boolean(1);
  }
  case ZX_BUILTIN_REFLECT_HAS:
    return zx_boolean(zx_has(r, target, arg));
  case ZX_BUILTIN_REFLECT_KEYS:
    return all_keys(r, target);
  case ZX_BUILTIN_REFLECT_DELETE:
  case ZX_BUILTIN_DELETE: {
    ZxValue key = property_key(r, arg);
    NumericView *view = as_view(target);
    double numeric;
    if (view && typed_index(r, key, &numeric)) {
      int exists = isfinite(numeric) && numeric >= 0 && !signbit(numeric) &&
                   trunc(numeric) == numeric && numeric < view->length;
      if (exists && !reflect) {
        property_error(r, "cannot delete typed array element");
      }
      return zx_boolean(!exists);
    }
    if (target.type == ZX_ARRAY) {
      if (template_array(target) && get_descriptor(r, target, key).type != ZX_VOID) {
        if (!reflect) {
          property_error(r, "cannot delete a frozen template property");
        }
        return zx_boolean(0);
      }
      size_t index;
      if (array_key(key, &index)) {
        int ok = delete_array_index(r, target, index);
        if (!ok && !reflect) {
          property_error(r, "cannot delete non-configurable array property");
        }
        return zx_boolean(ok);
      }
      if (named(key, "length")) {
        if (!reflect) {
          property_error(r, "cannot delete array length");
        }
        return zx_boolean(0);
      }
      if (!target.heap->data) {
        return zx_boolean(1);
      }
      target = (ZxValue){ZX_OBJECT, .heap = target.heap->data};
    }
    if (target.type == ZX_FUNCTION || target.type == ZX_USERDATA) {
      target = property_storage(r, target, 0);
      if (target.type == ZX_VOID) {
        return zx_boolean(1);
      }
    }
    if (target.type != ZX_OBJECT) {
      property_error(r, "expected an ordinary object");
    }
    if (own_field(r, target, key) &&
        !(property_state(r, target, key).flags & PROP_CONFIG)) {
      if (!reflect) {
        property_error(r, "cannot delete non-configurable property");
      }
      return zx_boolean(0);
    }
    zx_object_delete(r, target, key);
    return zx_boolean(1);
  }
  case ZX_BUILTIN_REFLECT_CONSTRUCT: {
    ZxValue constructor = third;
    /* ProxyCreate does not consult newTarget.prototype. */
    if (native_function_is(r, target, proxy_constructor)) {
      return proxy_new(r, ZX_BUILTIN_PROXY, arg.heap->items, arg.heap->length);
    }
    if (target.heap->builtin == ZX_BUILTIN_BIGINT ||
        target.heap->builtin == ZX_BUILTIN_SYMBOL) {
      property_error(r, "cannot construct a BigInt or Symbol");
    }
    /* Check the executor before a possibly observable newTarget.prototype read. */
    int promise = target.heap->builtin == ZX_BUILTIN_PROMISE ||
                  native_function_is(r, target, promise_constructor);
    if (promise && (!arg.heap->length || arg.heap->items[0].type != ZX_FUNCTION)) {
      property_error(r, "Promise needs an executor");
    }
    /* These argument checks precede GetPrototypeFromConstructor. */
    collection_input(r, target.heap->builtin, arg.heap->items, arg.heap->length);
    /* BoundFunction.[[Construct]] prepends the captured arguments, ignores
     * bound this and substitutes newTarget at every matching bound layer. */
    if (native_function_is(r, target, call_bound_function)) {
      ZxValue *saved = target.heap->items;
      size_t count = saved[2].heap->length;
      if (arg.heap->length > SIZE_MAX - count) {
        property_error(r, "too many bound arguments");
      }
      ZxValue list = arg;
      if (count) {
        list = heap(r, ZX_ARRAY, count + arg.heap->length);
        memcpy(list.heap->items, saved[2].heap->items, count * sizeof(ZxValue));
        if (arg.heap->length) {
          memcpy(list.heap->items + count, arg.heap->items,
                 arg.heap->length * sizeof(ZxValue));
        }
      }
      ZxValue params[] = {saved[0], list,
                          equal(constructor, target) ? saved[0] : constructor};
      ZxRoots bound = {r->roots, params, 3};
      r->roots = &bound;
      ZxValue result = reflect_operation(r, id, params, 3);
      r->roots = bound.parent;
      return result;
    }
    /* Buffers validate size and DataView validates the initial range before
     * reading newTarget.prototype. A getter may mutate the backing store. */
    if (native_function_is(r, target, construct_numeric)) {
      int kind = (int)target.heap->items[0].number;
      if (zx_buffer_or_data_view(kind)) {
        /* Snapshot arguments before a coercion can mutate the source array. */
        ZxValue values[3];
        size_t count = arg.heap->length < 3 ? arg.heap->length : 3;
        for (size_t i = 0; i < count; i++) {
          values[i] = array_item(arg.heap, i);
        }
        ZxRoots saved = {r->roots, values, count};
        r->roots = &saved;
        ZxValue result = construct_storage(r, kind, values, count, constructor);
        r->roots = saved.parent;
        return result;
      }
    }
    ZxValue receiver = zx_object(r, NULL, NULL, 0);
    ZxRoots roots = {r->roots, &receiver, 1};
    r->roots = &roots;
    /* Primitive wrapper constructors convert before reading newTarget.prototype. */
    int boxed = target.heap->builtin == ZX_BUILTIN_NUMBER ||
                target.heap->builtin == 2 || target.heap->builtin == ZX_BUILTIN_BOOLEAN;
    if (boxed) {
      /* Only String called as a function accepts a Symbol argument. */
      ZxValue primitive = target.heap->builtin == 2 && arg.heap->length
                              ? zx_text(r, ordinary_primitive(r, arg.heap->items[0], 1))
                              : zx_call(r, target, arg.heap->items, arg.heap->length);
      receiver = reflection_builtin(r, ZX_BUILTIN_OBJECT, &primitive, 1);
    }
    /* A host-backed Function and a standalone one use the same creation
     * rules. The original constructor is independent of property writes. */
    ZxValue function_proto = known_prototype(r, "Function");
    int function_ctor = native_function_is(r, target, standalone_function) ||
                        (function_proto.type == ZX_FUNCTION &&
                         equal(function_proto.heap->items[0], target));
    ZxValue prototype = constructor_prototype(r, constructor);
    ZxValue realm =
        proxy_object(prototype) ? zx_void() : constructor_realm_target(r, constructor);
    if (native_function_is(r, realm, empty_function)) {
      ZxValue intrinsics = realm.heap->items[1];
      if (function_ctor) {
        prototype = read_field(r, intrinsics, "Function");
      } else if (promise) {
        prototype = read_field(r, intrinsics, "Promise");
      } else if (native_function_is(r, target, iterator_constructor)) {
        prototype = read_field(r, intrinsics, "Iterator");
      } else if (native_function_is(r, target, construct_numeric)) {
        prototype =
            read_field(r, intrinsics, zx_view_names[(int)target.heap->items[0].number]);
      } else {
        for (size_t i = 0; i < sizeof constructors / sizeof *constructors; i++) {
          if (target.heap->builtin == constructors[i].id) {
            prototype = read_field(r, intrinsics, constructors[i].name);
            break;
          }
        }
      }
    }
    if (proxy_object(prototype)) {
      object_info(r, receiver)->prototype = prototype;
    } else if (native_function_is(r, realm, empty_function)) {
      /* GetPrototypeFromConstructor uses the constructor's realm. */
      object_info(r, receiver)->prototype = realm.heap->items[0];
    }
    /* A derived Object constructor allocates from newTarget.prototype and
     * ignores its arguments. A direct Object(value) still performs boxing. */
    if (target.heap->builtin == ZX_BUILTIN_OBJECT && !equal(target, constructor)) {
      r->roots = roots.parent;
      return receiver;
    }
    if (boxed) {
      r->roots = roots.parent;
      return receiver;
    }
    ZxValue result = invoke_with_context(r, target, receiver, arg.heap->items,
                                         promise ? 1 : arg.heap->length, constructor);
    if (native_function_is(r, target, construct_numeric) && proxy_object(prototype)) {
      result.heap->items[1] = prototype;
    }
    if ((promise || !equal(target, constructor)) && proxy_object(prototype) &&
        proxy_object(result) &&
        (target.heap->builtin == ZX_BUILTIN_ARRAY ||
         (target.heap->builtin >= ZX_BUILTIN_MAP &&
          target.heap->builtin <= ZX_BUILTIN_FINALIZATION_REGISTRY) ||
         target.heap->builtin == ZX_BUILTIN_REGEXP ||
         target.heap->builtin == ZX_BUILTIN_DATE || promise ||
         target.heap->builtin == ZX_BUILTIN_DISPOSABLE_STACK ||
         target.heap->builtin == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK ||
         ZX_ERROR_CONSTRUCTOR(target.heap->builtin) || function_ctor ||
         native_function_is(r, target, temporal_construct))) {
      if (!set_parent(r, result, prototype)) {
        property_error(r, "cannot initialize constructed prototype");
      }
    }
    r->roots = roots.parent;
    return proxy_object(result) ? result : receiver;
  }
  case ZX_BUILTIN_REFLECT_APPLY:
    return invoke_with_receiver(r, target, arg, third.heap->items, third.heap->length);
  default:
    zx_error("invalid reflection operation");
  }
}

static int is_array_object(ZxRuntime *r, ZxValue target) {
  while (is_proxy(target)) {
    target = proxy_data(target)->target;
    if (target.type == ZX_VOID) {
      property_error(r, "revoked array proxy");
    }
  }
  return target.type == ZX_ARRAY;
}

static ZxValue array_species_create(ZxRuntime *r, ZxValue source, size_t length) {
  if (is_array_object(r, source) &&
      (is_proxy(source) || source.heap->data || source.heap->array_prototype)) {
    ZxValue ctor = read_field(r, source, "constructor");
    /* A foreign intrinsic Array constructor does not provide species for
     * an array created in the active realm. */
    if (ctor.type == ZX_FUNCTION && ctor.heap->builtin == ZX_BUILTIN_ARRAY &&
        ctor.heap != zx_builtin(r, ZX_BUILTIN_ARRAY).heap) {
      ctor = zx_void();
    }
    if (proxy_object(ctor)) {
      ZxRoots roots = {r->roots, &ctor, 1};
      r->roots = &roots;
      ctor = zx_get(r, ctor, well_known_key(r, "species"));
      r->roots = roots.parent;
      if (ctor.type == ZX_NULL) {
        ctor = zx_void();
      }
    }
    if (ctor.type != ZX_VOID) {
      ZxValue size = zx_number(length);
      ZxValue args[] = {ctor, zx_array(r, &size, 1)};
      ZxRoots roots = {r->roots, args, 2};
      r->roots = &roots;
      ZxValue result = reflection_builtin(r, ZX_BUILTIN_REFLECT_CONSTRUCT, args, 2);
      r->roots = roots.parent;
      return result;
    }
  }
  if (length > UINT32_MAX) {
    numeric_range_error(r, "invalid array length");
  }
  ZxValue size = zx_number(length);
  return builtin_call(r, ZX_BUILTIN_ARRAY, &size, 1);
}

static void initialize_regexp_prototype(ZxRuntime *, ZxValue);

/* Standalone native programs have no Document. Their Function intrinsic
 * still owns a constructor. Literal bodies are compiled by the frontend. */
static ZxValue empty_function(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)r;
  (void)fn;
  (void)args;
  (void)n;
  return zx_void();
}

static ZxValue standalone_function(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t n) {
  if (n > 1 || (n && !named(args[0], ""))) {
    property_error(r, "Function source must be known at compile time");
  }
  ZxValue object_proto = fn.heap->items[1];
  ZxValue created = zx_native_closure(r, empty_function, fn.heap->items + 1, 2);
  ZxValue proto = zx_object(r, NULL, NULL, 0);
  object_info(r, proto)->prototype = object_proto;
  builtin_field(r, proto, "constructor", created, PROP_WRITE | PROP_CONFIG);
  ZxValue fields = function_fields(r, created, 1);
  object_info(r, fields)->prototype = read_field(r, fn.heap->items[2], "Function");
  builtin_field(r, fields, "prototype", proto, PROP_WRITE);
  builtin_field(r, fields, "name", zx_utf8(r, "anonymous"), PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(0), PROP_CONFIG);
  return created;
}

#ifndef ZX_NO_ASYNC
static ZxValue empty_async_function(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  return zx_promise_resolve(r, zx_promise_new(r), zx_void());
}

#endif

/* Indirect access (including through a Proxy) must see the constructor
 * on the correct prototype even when there is no compiled source call. */
static ZxValue dynamic_function_constructor(ZxRuntime *r, ZxValue fn,
                                            const ZxValue *args, size_t n) {
  if (!named(fn.heap->items[1], "AsyncFunction")) {
    property_error(r, "Generator source must be known at compile time");
  }
#ifdef ZX_NO_ASYNC
  (void)args;
  (void)n;
  property_error(r, "async functions are unavailable");
  return zx_void();
#else
  if (n > 1 || (n && !named(args[0], ""))) {
    property_error(r, "AsyncFunction source must be known at compile time");
  }
  ZxValue created = zx_native_closure(r, empty_async_function, NULL, 0);
  ZxValue fields = function_fields(r, created, 1);
  object_info(r, fields)->prototype = fn.heap->items[0];
  builtin_field(r, fields, "name", zx_utf8(r, "anonymous"), PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(0), PROP_CONFIG);
  return created;
#endif
}

static ZxValue prototype_accessor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "missing prototype accessor receiver");
  return zx_void();
}

static ZxValue access_prototype(ZxRuntime *r, ZxValue fn, ZxValue target,
                                const ZxValue *args, size_t n) {
  if (target.type == ZX_VOID || target.type == ZX_NULL) {
    property_error(r, "invalid prototype accessor receiver");
  }
  if (!zx_truth(fn.heap->items[0])) {
    return is_proxy(target) ? proxy_reflect(r, ZX_BUILTIN_REFLECT_PROTOTYPE, &target, 1)
                            : object_prototype(r, target);
  }
  if (proxy_object(target) && n && (args[0].type == ZX_NULL || proxy_object(args[0]))) {
    ZxValue pair[] = {target, args[0]};
    reflection_builtin(r, ZX_BUILTIN_OBJECT_SET_PROTOTYPE, pair, 2);
  }
  return zx_void();
}

static ZxValue prototype_method(ZxRuntime *r, int setter) {
  ZxValue mode = zx_boolean(setter);
  ZxValue fn = zx_native_closure(r, prototype_accessor, &mode, 1);
  ZxValue fields = function_fields(r, fn, 1);
  builtin_field(r, fields, "name",
                zx_utf8(r, setter ? "set __proto__" : "get __proto__"), PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(setter), PROP_CONFIG);
  return fn;
}

static ZxValue primitive_function(ZxRuntime *r, ZxValue kind, const char *name,
                                  int arity) {
  ZxValue pair[] = {kind, zx_utf8(r, name)};
  ZxValue fn = zx_native_closure(r, primitive_method, pair, 2);
  ZxValue fields = function_fields(r, fn, 1);
  builtin_field(r, fields, "name", pair[1], PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(arity), PROP_CONFIG);
  return fn;
}

typedef struct {
  const char *name;
  unsigned arity;
} PrototypeMethod;

static void define_prototype_method(ZxRuntime *r, ZxValue holder,
                                    PrototypeMethod method, ZxValue fn) {
  ZxValue fields = function_fields(r, fn, 1);
  builtin_field(r, fields, "length", zx_number(method.arity), PROP_CONFIG);
  builtin_field(r, fields, "name", zx_utf8(r, method.name), PROP_CONFIG);
  builtin_field(r, holder, method.name, fn, PROP_WRITE | PROP_CONFIG);
}

static void initialize_prototype(ZxRuntime *r, ZxValue name, ZxValue proto) {
  const int method = PROP_WRITE | PROP_CONFIG;
  if (proto.type == ZX_ARRAY) {
    ZxValue fields = array_fields(r, proto, 1);
    builtin_field(r, fields, "constructor", zx_builtin(r, ZX_BUILTIN_ARRAY), method);
    for (size_t i = 0; i < sizeof array_method_names / sizeof *array_method_names;
         ++i) {
      const char *key = array_method_names[i];
      ZxValue fn = sequence_member(r, ZX_ARRAY, zx_void(), zx_utf8(r, key));
      builtin_field(r, fields, key, fn, method);
      if (!strcmp(key, "values")) {
        ZxValue iterator = well_known_key(r, "iterator");
        put_field(r, fields, iterator, fn);
        save_state(r, fields, iterator, (PropertyState){.flags = method});
      }
    }
    return;
  }
  if (named(name, "Function")) {
    ZxValue members = function_fields(r, proto, 1);
    object_info(r, members)->prototype = intrinsic_prototype(r, zx_utf8(r, "Object"));
    builtin_field(r, members, "length", zx_number(0), PROP_CONFIG);
    builtin_field(r, members, "name", zx_utf8(r, ""), PROP_CONFIG);
    /* Restricted properties are inherited accessors. Membership checks must
     * not invoke their getter, while both reads and writes call the thrower. */
    ZxValue deny = zx_native_closure(r, restricted_function_property, NULL, 0);
    const char *const restricted[] = {"caller", "arguments"};
    for (size_t i = 0; i < sizeof restricted / sizeof *restricted; i++) {
      ZxValue key = zx_utf8(r, restricted[i]);
      put_field(r, members, key, zx_void());
      save_state(r, members, key,
                 (PropertyState){PROP_CONFIG | PROP_ACCESSOR, deny, deny});
    }
    ZxValue document = r->builtins[ZX_BUILTIN_DOCUMENT];
    if (r->function_constructor && document.type == ZX_FUNCTION &&
        document.heap->builtin == ZX_HEAP_NATIVE) {
      /* Accessing a shared function method must not allocate a DOM or run
       * user-defined accessors during window initialization. */
      ZxValue ctor = zx_native_closure(r, r->function_constructor, &document, 1);
      ZxValue fields = function_fields(r, ctor, 1);
      builtin_field(r, fields, "length", zx_number(1), PROP_CONFIG);
      builtin_field(r, fields, "name", zx_utf8(r, "Function"), PROP_CONFIG);
      builtin_field(r, fields, "prototype", proto, 0);
      builtin_field(r, members, "constructor", ctor, method);
    } else {
      ZxValue fields = zx_object(r, NULL, NULL, 0);
      builtin_field(r, fields, "length", zx_number(1), PROP_CONFIG);
      builtin_field(r, fields, "name", zx_utf8(r, "Function"), PROP_CONFIG);
      builtin_field(r, fields, "prototype", proto, 0);
      ZxValue captures[] = {fields, intrinsic_prototype(r, zx_utf8(r, "Object")),
                            r->prototypes};
      ZxValue ctor = zx_native_closure(r, standalone_function, captures, 3);
      ctor.heap->function_properties = ctor.heap->items;
      builtin_field(r, members, "constructor", ctor, method);
    }
    proto.heap->items[0] = raw_field(r, members, zx_utf8(r, "constructor"));
    const PrototypeMethod methods[] = {
        {"call", 1}, {"apply", 2}, {"bind", 1}, {"toString", 0}};
    for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
      ZxValue capture[] = {proto, zx_utf8(r, methods[i].name)};
      define_prototype_method(r, members, methods[i],
                              zx_native_closure(r, function_method, capture, 2));
    }
    ZxValue key = well_known_key(r, "hasInstance");
    ZxValue check = zx_native_closure(r, function_has_instance, NULL, 0);
    ZxValue fields = function_fields(r, check, 1);
    builtin_field(r, fields, "name", zx_utf8(r, "[Symbol.hasInstance]"), PROP_CONFIG);
    builtin_field(r, fields, "length", zx_number(1), PROP_CONFIG);
    put_field(r, members, key, check);
    save_state(r, members, key, (PropertyState){0});
    return;
  }
  if (proto.type != ZX_OBJECT) {
    return;
  }
  int generator =
      named(name, "GeneratorFunction") || named(name, "AsyncGeneratorFunction");
  if (generator || named(name, "AsyncFunction")) {
    ZxValue parent = intrinsic_prototype(r, zx_utf8(r, "Function"));
    object_info(r, proto)->prototype = parent;
    ZxValue captures[] = {proto, name};
    ZxValue ctor = zx_native_closure(r, dynamic_function_constructor, captures, 2);
    ZxValue fields = function_fields(r, ctor, 1);
    object_info(r, fields)->prototype = parent.heap->items[0];
    builtin_field(r, fields, "name", name, PROP_CONFIG);
    builtin_field(r, fields, "length", zx_number(1), PROP_CONFIG);
    builtin_field(r, fields, "prototype", proto, 0);
    builtin_field(r, proto, "constructor", ctor, PROP_CONFIG);
  }
  if (initialize_iterator_prototype(r, name, proto)) {
    return;
  }
  if (generator) {
    int async = named(name, "AsyncGeneratorFunction");
    ZxValue instance =
        intrinsic_prototype(r, zx_utf8(r, async ? "AsyncGenerator" : "Generator"));
    builtin_field(r, proto, "prototype", instance, PROP_CONFIG);
    builtin_field(r, instance, "constructor", proto, PROP_CONFIG);
  } else if (named(name, "Generator") || named(name, "AsyncGenerator")) {
    int async = named(name, "AsyncGenerator");
    object_info(r, proto)->prototype =
        intrinsic_prototype(r, zx_utf8(r, async ? "AsyncIterator" : "Iterator"));
  }
  if (generator || named(name, "AsyncFunction") || named(name, "Generator") ||
      named(name, "AsyncGenerator")) {
    ZxValue tag = well_known_key(r, "toStringTag");
    put_field(r, proto, tag, name);
    save_state(r, proto, tag, (PropertyState){.flags = PROP_CONFIG});
    return;
  }
  for (size_t i = 0; i < sizeof constructors / sizeof *constructors; i++) {
    if (named(name, constructors[i].name)) {
      builtin_field(r, proto, "constructor", zx_builtin(r, constructors[i].id), method);
      break;
    }
  }
  if (named(name, "TypedArray")) {
    ZxValue ctor = zx_native_closure(r, abstract_typed_array, NULL, 0);
    ZxValue fields = function_fields(r, ctor, 1);
    builtin_field(r, fields, "name", name, PROP_CONFIG);
    builtin_field(r, fields, "length", zx_number(0), PROP_CONFIG);
    builtin_field(r, fields, "prototype", proto, 0);
    builtin_field(r, proto, "constructor", ctor, method);
    define_species(r, fields);
    initialize_typed_array_getters(r, proto);
    const char *const names[] = {"from", "of"};
    for (int j = 0; j < 2; j++) {
      ZxValue op = zx_number(j ? ZX_TA_OF : ZX_TA_FROM);
      ZxValue fn = zx_native_closure(r, typed_static, &op, 1);
      ZxValue props = function_fields(r, fn, 1);
      builtin_field(r, props, "name", zx_utf8(r, names[j]), PROP_CONFIG);
      builtin_field(r, props, "length", zx_number(!j), PROP_CONFIG);
      builtin_field(r, fields, names[j], fn, method);
    }
    return;
  }
  for (int i = ZX_TA_BUFFER; i < ZX_TA_COUNT; i++) {
    if (!named(name, zx_view_names[i])) {
      continue;
    }
    ZxValue kind = zx_number(i);
    ZxValue ctor = zx_native_closure(r, construct_numeric, &kind, 1);
    builtin_field(r, proto, "constructor", ctor, method);
    ZxValue fields = function_fields(r, ctor, 1);
    builtin_field(r, fields, "prototype", proto, 0);
    builtin_field(r, fields, "name", name, PROP_CONFIG);
    if (zx_buffer_kind(i)) {
      define_species(r, fields);
    }
    int typed = !zx_buffer_or_data_view(i);
    builtin_field(r, fields, "length", zx_number(typed ? 3 : 1), PROP_CONFIG);
    if (typed) {
      ZxValue parent = intrinsic_prototype(r, zx_utf8(r, "TypedArray"));
      object_info(r, proto)->prototype = parent;
      object_info(r, fields)->prototype = read_field(r, parent, "constructor");
      ZxValue width = zx_number(zx_typed_bytes(i));
      builtin_field(r, fields, "BYTES_PER_ELEMENT", width, 0);
      builtin_field(r, proto, "BYTES_PER_ELEMENT", width, 0);
      if (i == ZX_TA_U8) {
        const char *const names[] = {"fromBase64", "fromHex"};
        for (int j = 0; j < 2; j++) {
          ZxValue hex = zx_boolean(j);
          ZxValue fn = zx_native_closure(r, typed_byte_decoder, &hex, 1);
          ZxValue props = function_fields(r, fn, 1);
          builtin_field(r, props, "name", zx_utf8(r, names[j]), PROP_CONFIG);
          builtin_field(r, props, "length", zx_number(1), PROP_CONFIG);
          builtin_field(r, fields, names[j], fn, method);
        }
      }
    } else {
      initialize_buffer_prototype(r, proto, i);
    }
    return;
  }
  for (int i = ZX_BUILTIN_MAP; i <= ZX_BUILTIN_FINALIZATION_REGISTRY; i++) {
    if (named(name, collection_classes[i - ZX_BUILTIN_MAP].name)) {
      initialize_collection(r, proto, i);
      ZxValue tag = well_known_key(r, "toStringTag");
      put_field(r, proto, tag, name);
      save_state(r, proto, tag, (PropertyState){.flags = PROP_CONFIG});
      return;
    }
  }
  if (named(name, "Promise")) {
    /* Keep the binding independent of writes to Promise.prototype.constructor.
     * Older ZX images still invoke builtin 58 directly to construct a promise. */
    ZxValue fields = function_fields(r, zx_builtin(r, ZX_BUILTIN_PROMISE), 1);
    ZxValue ctor = zx_native_closure(r, promise_constructor, &fields, 1);
    ctor.heap->function_properties = ctor.heap->items;
    builtin_field(r, fields, "prototype", proto, 0);
    builtin_field(r, proto, "constructor", ctor, method);
    put_field(r, r->prototypes, zx_utf8(r, "PromiseConstructor"), ctor);
#ifndef ZX_NO_ASYNC
    const char *names[] = {"then", "catch", "finally"};
    for (size_t i = 0; i < 3; i++) {
      ZxValue key = zx_utf8(r, names[i]);
      ZxValue fn = zx_native_closure(r, promise_method, &key, 1);
      ZxValue fields = function_fields(r, fn, 1);
      builtin_field(r, fields, "length", zx_number(i ? 1 : 2), PROP_CONFIG);
      builtin_field(r, fields, "name", key, PROP_CONFIG);
      builtin_field(r, proto, names[i], fn, method);
    }
    ZxValue tag = well_known_key(r, "toStringTag");
    put_field(r, proto, tag, name);
    save_state(r, proto, tag, (PropertyState){.flags = PROP_CONFIG});
#endif
    return;
  }
  if (named(name, "Error")) {
    builtin_field(r, proto, "toString",
                  zx_native_closure(r, error_string_method, &proto, 1), method);
    ZxValue stack = zx_utf8(r, "stack");
    put_field(r, proto, stack, zx_void());
    save_state(
        r, proto, stack,
        (PropertyState){.flags = PROP_CONFIG | PROP_ACCESSOR,
                        .get = zx_native_closure(r, error_stack_getter, NULL, 0)});
  } else if (named(name, "Object")) {
    object_info(r, proto)->prototype = zx_null();
    ZxValue key = zx_utf8(r, "__proto__");
    put_field(r, proto, key, zx_void());
    save_state(r, proto, key,
               (PropertyState){PROP_CONFIG | PROP_ACCESSOR, prototype_method(r, 0),
                               prototype_method(r, 1)});
    const PrototypeMethod methods[] = {{"__defineGetter__", 2},
                                       {"__defineSetter__", 2},
                                       {"__lookupGetter__", 1},
                                       {"__lookupSetter__", 1},
                                       {"hasOwnProperty", 1},
                                       {"isPrototypeOf", 1},
                                       {"propertyIsEnumerable", 1},
                                       {"toLocaleString", 0},
                                       {"toString", 0},
                                       {"valueOf", 0}};
    for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
      ZxValue captured[] = {zx_void(), zx_utf8(r, methods[i].name)};
      define_prototype_method(r, proto, methods[i],
                              zx_native_closure(r, object_method_call, captured, 2));
    }
  } else if (named(name, "Date")) {
    initialize_date_prototype(r, proto);
  } else if (named(name, "Number") || named(name, "String")) {
    const char *const numbers[] = {"toString",    "toLocaleString", "toFixed",
                                   "toPrecision", "toExponential",  "valueOf"};
    int number = named(name, "Number");
    ZxValue primitive = number ? zx_number(0) : zx_utf8(r, "");
    object_info(r, proto)->boxed = primitive;
    if (!number) {
      builtin_field(r, proto, "length", zx_number(0), 0);
    }
    size_t count = number ? sizeof numbers / sizeof *numbers
                          : sizeof zx_string_api / sizeof *zx_string_api;
    for (size_t i = 0; i < count; i++) {
      const char *key = number ? numbers[i] : zx_string_api[i].name;
      builtin_field(r, proto, key,
                    sequence_member(r, primitive.type, number ? zx_void() : primitive,
                                    zx_utf8(r, key)),
                    method);
    }
  } else if (named(name, "Boolean") || named(name, "BigInt") || named(name, "Symbol")) {
    int bigint = named(name, "BigInt");
    builtin_field(r, proto, "valueOf", primitive_function(r, name, "valueOf", 0),
                  method);
    builtin_field(r, proto, "toString", primitive_function(r, name, "toString", bigint),
                  method);
    if (named(name, "Boolean")) {
      object_info(r, proto)->boxed = zx_boolean(0);
      return;
    }
    ZxValue key = well_known_key(r, "toStringTag");
    put_field(r, proto, key, name);
    save_state(r, proto, key, (PropertyState){.flags = PROP_CONFIG});
    if (bigint) {
      builtin_field(r, proto, "toLocaleString",
                    primitive_function(r, name, "toLocaleString", 0), method);
    } else {
      key = well_known_key(r, "toPrimitive");
      put_field(r, proto, key, primitive_function(r, name, "[Symbol.toPrimitive]", 1));
      save_state(r, proto, key, (PropertyState){.flags = PROP_CONFIG});
      key = zx_utf8(r, "description");
      put_field(r, proto, key, zx_void());
      save_state(
          r, proto, key,
          (PropertyState){.flags = PROP_CONFIG | PROP_ACCESSOR,
                          .get = primitive_function(r, name, "get description", 0)});
    }
  } else if (named(name, "RegExp")) {
    initialize_regexp_prototype(r, proto);
  }
}
