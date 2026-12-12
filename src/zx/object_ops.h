/* Object operations enumerate canonical array indices first, string keys in
 * insertion order next, and symbols last. Only assignment includes symbols. */
static ZxValue property_key(ZxRuntime *r, ZxValue key) {
  return zx_is_symbol(key) ? key : zx_text(r, key);
}

static int same_value(ZxValue a, ZxValue b) {
  if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
    if (isnan(a.number) && isnan(b.number)) {
      return 1;
    }
    if (a.number == 0 && b.number == 0) {
      return signbit(a.number) == signbit(b.number);
    }
  }
  return equal(a, b);
}

static ZxValue object_list(ZxRuntime *r, ZxValue source, int id) {
  if (source.type == ZX_NULL || source.type == ZX_VOID) {
    zx_error("cannot enumerate null or undefined");
  }
  int names = id == ZX_BUILTIN_OBJECT_NAMES;
  int indexed = source.type == ZX_ARRAY || source.type == ZX_STRING || as_view(source);
  ZxValue live[] = {zx_array(r, NULL, 0), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  size_t length = 0;
  if (indexed) {
    length = source.type == ZX_STRING ? source.heap->length : sequence_length(source);
  } else if (source.type == ZX_OBJECT || is_proxy(source)) {
    live[1] = is_proxy(source) ? proxy_own_keys(r, source, 0, names)
                               : zx_object_names(r, source, names);
    length = live[1].heap->length;
  }
  for (size_t i = 0; i < length; i++) {
    if (source.type == ZX_ARRAY && is_hole(source.heap->items[i])) {
      continue;
    }
    ZxValue index = zx_number(i);
    ZxValue key = indexed ? zx_text(r, index) : live[1].heap->items[i];
    live[2] = key;
    if (!names) {
      ZxValue value = zx_get(r, source, indexed ? index : key);
      ZxValue fields[] = {key, value};
      live[2] = id == ZX_BUILTIN_OBJECT_ENTRIES ? zx_array(r, fields, 2) : value;
    }
    zx_set(r, live[0], zx_number(live[0].heap->length), live[2]);
  }
  if (names && (source.type == ZX_ARRAY || source.type == ZX_STRING)) {
    zx_set(r, live[0], zx_number(live[0].heap->length), zx_utf8(r, "length"));
    if (template_array(source) && source.heap->data) {
      zx_set(r, live[0], zx_number(live[0].heap->length), zx_utf8(r, "raw"));
    }
  }
  r->roots = roots.parent;
  return live[0];
}

static ZxValue object_group(ZxRuntime *r, ZxValue source, ZxValue callback) {
  if (callback.type != ZX_FUNCTION) {
    zx_error("Object.groupBy requires a callback");
  }
  ZxValue live[] = {zx_object(r, NULL, NULL, 0), iterator_from(r, source), zx_void()};
  live[0].heap->builtin = ZX_NULL_PROTOTYPE;
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  size_t index = 0;
  while (iterator_pull(r, live[1], &live[2])) {
    ZxValue args[] = {live[2], zx_number(index++)};
    ZxValue key = property_key(r, array_callback(r, callback, args, 2));
    ZxValue group = zx_get(r, live[0], key);
    if (group.type == ZX_VOID) {
      group = zx_array(r, NULL, 0);
      zx_set(r, live[0], key, group);
    }
    zx_set(r, group, zx_number(group.heap->length), live[2]);
  }
  r->roots = roots.parent;
  return live[0];
}

static ZxValue object_from_entries(ZxRuntime *r, ZxValue source) {
  ZxValue live[] = {zx_object(r, NULL, NULL, 0), iterator_from(r, source), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  while (iterator_pull(r, live[1], &live[2])) {
    ZxValue item = live[2];
    if (item.type != ZX_OBJECT && item.type != ZX_ARRAY) {
      zx_error("expected a key-value entry");
    }
    ZxValue key = property_key(r, zx_get(r, item, zx_number(0)));
    zx_set(r, live[0], key, zx_get(r, item, zx_number(1)));
  }
  r->roots = roots.parent;
  return live[0];
}

static ZxValue object_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  if (!n) {
    zx_error("missing Object argument");
  }
  ZxValue source = args[0], second = n > 1 ? args[1] : zx_void();
  switch (id) {
  case ZX_BUILTIN_OBJECT_VALUES:
  case ZX_BUILTIN_OBJECT_NAMES:
  case ZX_BUILTIN_OBJECT_ENTRIES:
    return object_list(r, source, id);
  case ZX_BUILTIN_OBJECT_FROM_ENTRIES:
    return object_from_entries(r, source);
  case ZX_BUILTIN_OBJECT_IS:
    return zx_boolean(same_value(source, second));
  case ZX_BUILTIN_OBJECT_HAS_OWN: {
    ZxValue key = property_key(r, second);
    if (is_proxy(source)) {
      return zx_boolean(proxy_reflect(r, ZX_BUILTIN_REFLECT_DESCRIPTOR, args, n).type !=
                        ZX_VOID);
    }
    if (source.type == ZX_OBJECT) {
      return zx_boolean(object_key(r, source.heap, key, NULL) < source.heap->length);
    }
    if (source.type == ZX_STRING || source.type == ZX_ARRAY) {
      if (named(key, "length")) {
        return zx_boolean(1);
      }
      size_t i;
      if (array_key(key, &i)) {
        return zx_boolean(i < source.heap->length && (source.type == ZX_STRING ||
                                                      !is_hole(source.heap->items[i])));
      }
      ZxHeap *fields = source.type == ZX_ARRAY ? source.heap->data : NULL;
      return zx_boolean(fields && object_key(r, fields, key, NULL) < fields->length);
    }
    if (source.type == ZX_NULL || source.type == ZX_VOID) {
      zx_error("cannot convert null or undefined to object");
    }
    return zx_boolean(0);
  }
  case ZX_BUILTIN_OBJECT_GROUP_BY:
    return object_group(r, source, second);
  case ZX_BUILTIN_OBJECT_ASSIGN:
    if (source.type != ZX_OBJECT) {
      zx_error("expected a record target");
    }
    for (size_t i = 1; i < n; i++) {
      if (args[i].type == ZX_NULL || args[i].type == ZX_VOID) {
        continue;
      }
      ZxValue live[] = {object_list(r, args[i], ZX_BUILTIN_OBJECT_ENTRIES),
                        own_symbols(r, args[i])};
      ZxRoots roots = {r->roots, live, 2};
      r->roots = &roots;
      for (size_t j = 0; j < live[0].heap->length; j++) {
        ZxValue *pair = live[0].heap->items[j].heap->items;
        zx_set(r, source, pair[0], pair[1]);
      }
      for (size_t j = 0; j < live[1].heap->length; j++) {
        ZxValue key = live[1].heap->items[j];
        if (zx_enumerable(r, args[i], key)) {
          zx_set(r, source, key, zx_get(r, args[i], key));
        }
      }
      r->roots = roots.parent;
    }
    return source;
  default:
    zx_error("invalid object operation");
  }
}
