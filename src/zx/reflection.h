/* Descriptor conversion and ordinary internal operations. The descriptors
 * exposed to user code are snapshots, never references to the side table. */
static int own_field(ZxRuntime *r, ZxValue obj, ZxValue key) {
  return obj.type == ZX_OBJECT && object_key(r, obj.heap, key, NULL) < obj.heap->length;
}

static int has_field(ZxRuntime *r, ZxValue obj, const char *name) {
  return zx_has(r, obj, zx_utf8(r, name));
}

static ZxValue read_field(ZxRuntime *r, ZxValue obj, const char *name) {
  return zx_get(r, obj, zx_utf8(r, name));
}

static int extensible(ZxValue obj) {
  if (template_array(obj)) {
    return 0;
  }
  if (obj.type != ZX_OBJECT) {
    return obj.type == ZX_ARRAY || obj.type == ZX_FUNCTION || obj.type == ZX_USERDATA;
  }
  ObjectIndex *info = obj.heap->data;
  return !info || !info->fixed;
}

static int set_parent(ZxRuntime *r, ZxValue obj, ZxValue parent) {
  if (parent.type != ZX_NULL && parent.type != ZX_OBJECT && parent.type != ZX_ARRAY &&
      parent.type != ZX_FUNCTION) {
    property_error(r, "invalid prototype");
  }
  if (equal(object_prototype(r, obj), parent)) {
    return 1;
  }
  if (obj.type != ZX_OBJECT || !extensible(obj)) {
    return 0;
  }
  for (ZxValue v = parent; v.type == ZX_OBJECT; v = parent_record(v)) {
    if (equal(obj, v)) {
      return 0;
    }
  }
  object_info(r, obj)->prototype = parent;
  return 1;
}

static ZxValue get_descriptor(ZxRuntime *r, ZxValue target, ZxValue key) {
  PropertyState state = {0};
  ZxValue value = zx_void();
  if (target.type == ZX_OBJECT) {
    if (!own_field(r, target, key)) {
      return zx_void();
    }
    state = property_state(r, target, key);
    value = raw_field(r, target, key);
  } else if (target.type == ZX_ARRAY || target.type == ZX_STRING || as_view(target)) {
    if (named(key, "length") && !as_view(target)) {
      value = zx_number(target.heap->length);
      state.flags = target.type == ZX_ARRAY && !template_array(target) ? PROP_WRITE : 0;
    } else if (template_array(target) && target.heap->data && named(key, "raw")) {
      value = zx_get(r, target, key);
    } else {
      if (key.type != ZX_STRING) {
        return zx_void();
      }
      ZxValue index = zx_builtin_number(r, &key, 1);
      double length =
          target.type == ZX_STRING ? target.heap->length : sequence_length(target);
      if (!(index.number >= 0 && index.number < length &&
            index.number == trunc(index.number) && equal(key, zx_text(r, index)))) {
        return zx_void();
      }
      if (target.type == ZX_ARRAY &&
          is_hole(target.heap->items[(size_t)index.number])) {
        return zx_void();
      }
      state.flags =
          target.type == ZX_STRING || template_array(target) ? PROP_ENUM : PROP_DEFAULT;
      value = zx_get(r, target, index);
    }
  } else {
    if (target.type == ZX_VOID || target.type == ZX_NULL) {
      property_error(r, "expected a property target");
    }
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

static int define_field(ZxRuntime *r, ZxValue target, ZxValue key, ZxValue spec) {
  if (spec.type != ZX_OBJECT || target.type != ZX_OBJECT) {
    property_error(r, "expected an object and property descriptor");
  }
  int exists = own_field(r, target, key);
  int data = has_field(r, spec, "value") || has_field(r, spec, "writable");
  int accessor = has_field(r, spec, "get") || has_field(r, spec, "set");
  if (data && accessor) {
    property_error(r, "invalid mixed accessor and data descriptor");
  }
  if (!exists && !extensible(target)) {
    return 0;
  }
  PropertyState old = exists ? property_state(r, target, key)
                             : (PropertyState){0, zx_void(), zx_void()};
  PropertyState state = old;
  ZxValue previous = raw_field(r, target, key), value = previous;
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
    if ((state.get.type != ZX_VOID && state.get.type != ZX_FUNCTION) ||
        (state.set.type != ZX_VOID && state.set.type != ZX_FUNCTION)) {
      property_error(r, "expected an accessor function");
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
  put_field(r, target, key, value);
  save_state(r, target, key, state);
  return 1;
}

static ZxValue all_keys(ZxRuntime *r, ZxValue target) {
  ZxValue keys = object_list(r, target, ZX_BUILTIN_OBJECT_NAMES);
  ZxValue symbols = own_symbols(r, target);
  for (size_t i = 0; i < symbols.heap->length; i++) {
    zx_set(r, keys, zx_number(keys.heap->length), symbols.heap->items[i]);
  }
  return keys;
}

static ZxValue many_descriptors(ZxRuntime *r, ZxValue target, ZxValue source,
                                int define) {
  ZxValue live[] = {target, source, all_keys(r, source)};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (size_t i = 0; i < live[2].heap->length; i++) {
    ZxValue key = live[2].heap->items[i];
    if (define) {
      if (zx_enumerable(r, source, key) &&
          !define_field(r, target, key, zx_get(r, source, key))) {
        property_error(r, "cannot define property");
      }
    } else {
      ZxValue desc = get_descriptor(r, source, key);
      if (desc.type != ZX_VOID) {
        put_field(r, target, key, desc);
      }
    }
  }
  r->roots = roots.parent;
  return target;
}

static int integrity_level(ZxRuntime *r, ZxValue obj, int freeze, int change) {
  if (obj.type != ZX_OBJECT) {
    if (change && extensible(obj)) {
      property_error(r, "unsupported integrity target");
    }
    return !extensible(obj);
  }
  if (change) {
    object_info(r, obj)->fixed = 1;
  } else if (extensible(obj)) {
    return 0;
  }
  for (size_t i = 0; i < obj.heap->length; i++) {
    ZxValue key = obj.heap->keys[i];
    PropertyState state = property_state(r, obj, key);
    int mask = PROP_CONFIG | (freeze ? PROP_WRITE : 0);
    if (!(state.flags & mask)) {
      continue;
    }
    if (!change) {
      return 0;
    }
    state.flags &= ~mask;
    save_state(r, obj, key, state);
  }
  return 1;
}

static ZxValue object_method_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t n) {
  ZxValue target = fn.heap->items[0], name = fn.heap->items[1];
  if (fn.heap->items[2].type == ZX_BOOLEAN) {
    if (!n) {
      property_error(r, "missing method receiver");
    }
    target = *args++;
    n--;
  }
  ZxValue arg = n ? args[0] : zx_void();
  if (named(name, "isPrototypeOf")) {
    while (arg.type == ZX_OBJECT || arg.type == ZX_ARRAY || arg.type == ZX_FUNCTION ||
           arg.type == ZX_USERDATA) {
      arg = object_prototype(r, arg);
      if (equal(target, arg)) {
        return zx_boolean(1);
      }
    }
    return zx_boolean(0);
  }
  if (named(name, "hasOwnProperty") || named(name, "propertyIsEnumerable")) {
    ZxValue key = property_key(r, arg), desc = get_descriptor(r, target, key);
    return zx_boolean(
        desc.type != ZX_VOID &&
        (named(name, "hasOwnProperty") || zx_truth(read_field(r, desc, "enumerable"))));
  }
  ObjectIndex *info = target.type == ZX_OBJECT ? target.heap->data : NULL;
  ZxValue primitive = info ? info->boxed : zx_void();
  if (named(name, "valueOf")) {
    return primitive.type != ZX_VOID ? primitive : target;
  }
  if (primitive.type != ZX_VOID) {
    return zx_text(r, primitive);
  }
  return zx_utf8(r, target.type == ZX_ARRAY      ? "[object Array]"
                    : target.type == ZX_FUNCTION ? "[object Function]"
                                                 : "[object Object]");
}

static int object_method_name(ZxValue key) {
  return named(key, "hasOwnProperty") || named(key, "propertyIsEnumerable") ||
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
  ZxValue captured[] = {obj, key, zx_boolean(1)};
  ZxValue call = zx_native_closure(r, object_method_call, captured, 3);
  ZxValue name = zx_utf8(r, "call");
  captured[2] = zx_object(r, &name, &call, 1);
  ZxValue method = zx_native_closure(r, object_method_call, captured, 3);
  method.heap->function_properties = method.heap->items + 2;
  return method;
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

#include "proxy.h"

static ZxValue reflection_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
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
        put_field(r, result, zx_utf8(r, "length"), zx_number(target.heap->length));
      }
    }
    return result;
  }
  int reflect = id >= ZX_BUILTIN_REFLECT_GET && id <= ZX_BUILTIN_REFLECT_APPLY;
  if (proxy_data(target)) {
    if (reflect || id == ZX_BUILTIN_REFLECT_CONSTRUCT) {
      return proxy_reflect(r, id, args, n);
    }
    if (id == ZX_BUILTIN_OBJECT_DESCRIPTOR) {
      return proxy_reflect(r, ZX_BUILTIN_REFLECT_DESCRIPTOR, args, n);
    }
    if (id == ZX_BUILTIN_OBJECT_EXTENSIBLE) {
      return proxy_reflect(r, ZX_BUILTIN_REFLECT_EXTENSIBLE, args, n);
    }
    if (id == ZX_BUILTIN_OBJECT_DEFINE || id == ZX_BUILTIN_OBJECT_PREVENT ||
        id == ZX_BUILTIN_OBJECT_SET_PROTOTYPE || id == ZX_BUILTIN_DELETE) {
      int trap = id == ZX_BUILTIN_OBJECT_DEFINE    ? ZX_BUILTIN_REFLECT_DEFINE
                 : id == ZX_BUILTIN_OBJECT_PREVENT ? ZX_BUILTIN_REFLECT_PREVENT
                 : id == ZX_BUILTIN_DELETE         ? ZX_BUILTIN_REFLECT_DELETE
                                                   : ZX_BUILTIN_REFLECT_SET_PROTOTYPE;
      if (!zx_truth(proxy_reflect(r, trap, args, n))) {
        property_error(r, "proxy rejected operation");
      }
      return id == ZX_BUILTIN_DELETE ? zx_boolean(1) : target;
    }
  }
  if (reflect && target.type != ZX_OBJECT && target.type != ZX_ARRAY &&
      target.type != ZX_FUNCTION && target.type != ZX_USERDATA) {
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
    integrity_level(r, target, id == ZX_BUILTIN_OBJECT_FREEZE, 1);
    return target;
  case ZX_BUILTIN_OBJECT_PREVENT:
  case ZX_BUILTIN_REFLECT_PREVENT:
    if (target.type == ZX_OBJECT) {
      object_info(r, target)->fixed = 1;
    } else if (extensible(target)) {
      property_error(r, "unsupported extensibility target");
    }
    return reflect ? zx_boolean(1) : target;
  case ZX_BUILTIN_OBJECT_EXTENSIBLE:
  case ZX_BUILTIN_REFLECT_EXTENSIBLE:
    return zx_boolean(extensible(target));
  case ZX_BUILTIN_OBJECT_FROZEN:
  case ZX_BUILTIN_OBJECT_SEALED:
    return zx_boolean(integrity_level(r, target, id == ZX_BUILTIN_OBJECT_FROZEN, 0));
  case ZX_BUILTIN_REFLECT_PROTOTYPE:
    return object_prototype(r, target);
  case ZX_BUILTIN_OBJECT_SET_PROTOTYPE:
  case ZX_BUILTIN_REFLECT_SET_PROTOTYPE: {
    int ok = set_parent(r, target, arg);
    if (reflect) {
      return zx_boolean(ok);
    }
    if (!ok) {
      property_error(r, "cannot change prototype");
    }
    return target;
  }
  case ZX_BUILTIN_REFLECT_GET:
    return zx_get(r, target, target.type == ZX_OBJECT ? property_key(r, arg) : arg);
  case ZX_BUILTIN_REFLECT_SET:
    if (target.type == ZX_OBJECT) {
      return zx_boolean(record_write(r, target, property_key(r, arg), third,
                                     n > 3 ? args[3] : target));
    }
    zx_set(r, target, arg, third);
    return zx_boolean(1);
  case ZX_BUILTIN_REFLECT_HAS:
    return zx_boolean(zx_has(r, target, arg));
  case ZX_BUILTIN_REFLECT_KEYS:
    return all_keys(r, target);
  case ZX_BUILTIN_REFLECT_DELETE:
  case ZX_BUILTIN_DELETE: {
    ZxValue key = property_key(r, arg);
    if (target.type == ZX_ARRAY) {
      if (template_array(target) && get_descriptor(r, target, key).type != ZX_VOID) {
        if (!reflect) {
          property_error(r, "cannot delete a frozen template property");
        }
        return zx_boolean(0);
      }
      size_t index;
      if (array_key(key, &index)) {
        if (index < target.heap->length) {
          target.heap->items[index] = array_hole();
        }
        return zx_boolean(1);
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
      target = (ZxValue){ZX_OBJECT, 0, target.heap->data};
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
  case ZX_BUILTIN_REFLECT_CONSTRUCT:
    /* The frontend lowers class constructors to receiver factories. */
    if (target.type != ZX_FUNCTION || arg.type != ZX_ARRAY) {
      property_error(r, "expected a constructor and argument list");
    }
    return zx_call(r, target, arg.heap->items, arg.heap->length);
  case ZX_BUILTIN_REFLECT_APPLY:
    if (target.type != ZX_FUNCTION || third.type != ZX_ARRAY) {
      property_error(r, "expected a callable and argument list");
    }
    return zx_call(r, target, third.heap->items, third.heap->length);
  default:
    zx_error("invalid reflection operation");
  }
}
