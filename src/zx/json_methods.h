/* ECMAScript conversions and callbacks for the iterative JSON writer. Keep
 * the property list fixed for the entire traversal, even if user code mutates
 * the original replacer. */
static ZxValue json_unbox(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_OBJECT || !value.heap->data) {
    return value;
  }
  ZxValue boxed = ((ObjectIndex *)value.heap->data)->boxed;
  if (boxed.type == ZX_NUMBER) {
    return zx_number(property_number(r, value));
  }
  if (boxed.type == ZX_STRING) {
    return zx_text(r, value);
  }
  return boxed.type == ZX_BOOLEAN || big_data(boxed) ? boxed : value;
}

int zx_json_array_length(ZxRuntime *r, ZxValue value, size_t *length) {
  if (!is_array_object(r, value)) {
    return 0;
  }
  *length = array_like_length(r, value);
  return 1;
}

ZxValue zx_json_property(ZxRuntime *r, ZxValue holder, ZxValue key, ZxValue value,
                         ZxValue replacer) {
  ZxValue live[] = {key, value, zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  if (proxy_object(value) || big_data(value)) {
    live[2] = zx_get(r, value, zx_utf8(r, "toJSON"));
    if (live[2].type == ZX_FUNCTION) {
      live[1] = invoke_with_receiver(r, live[2], value, live, 1);
    }
  }
  if (replacer.type == ZX_FUNCTION) {
    live[1] = invoke_with_receiver(r, replacer, holder, live, 2);
  }
  value = json_unbox(r, live[1]);
  if (big_data(value)) {
    property_error(r, "cannot serialize a BigInt as JSON");
  }
  r->roots = roots.parent;
  return zx_is_symbol(value) || value.type == ZX_FUNCTION ? zx_void() : value;
}

static ZxValue json_stringify_options(ZxRuntime *r, ZxValue value, ZxValue replacer,
                                      ZxValue space) {
  ZxValue live[] = {value, replacer, space, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 5};
  r->roots = &roots;
  size_t length;
  if (zx_json_array_length(r, replacer, &length)) {
    live[1] = zx_array(r, NULL, 0);
    live[3] = zx_object(r, NULL, NULL, 0);
    for (size_t i = 0; i < length; i++) {
      live[4] = array_like_item(r, replacer, i);
      ZxValue item = live[4];
      if (item.type == ZX_OBJECT && item.heap->data) {
        item = ((ObjectIndex *)item.heap->data)->boxed;
      }
      if (item.type != ZX_STRING && item.type != ZX_NUMBER) {
        continue;
      }
      ZxValue key = zx_text(r, live[4]);
      if (!own_field(r, live[3], key)) {
        put_field(r, live[3], key, zx_boolean(1));
        put_array_index(r, live[1], live[1].heap->length, key);
      }
    }
  } else if (replacer.type != ZX_FUNCTION) {
    live[1] = zx_void();
  }
  space = json_unbox(r, space);
  if (space.type == ZX_NUMBER && space.number > 0) {
    size_t width = (size_t)fmin(10, space.number);
    uint16_t spaces[10];
    for (size_t i = 0; i < width; ++i) {
      spaces[i] = ' ';
    }
    live[2] = zx_string(r, spaces, width);
  } else if (space.type == ZX_STRING) {
    live[2] = space.heap->length <= 10 ? space : zx_string(r, space.heap->text, 10);
  } else {
    live[2] = zx_void();
  }
  ZxValue result = zx_json_write(r, value, live[1], live[2]);
  r->roots = roots.parent;
  return result;
}

/* Parsed object members are data properties, including keys such as
 * __proto__. They never invoke an inherited setter. */
void zx_json_member(ZxRuntime *r, ZxValue obj, ZxValue key, ZxValue value) {
  put_field(r, obj, key, value);
}

static int apply_descriptor(ZxRuntime *, ZxValue, ZxValue, ZxValue);

static ZxValue revive_property(ZxRuntime *r, ZxValue holder, ZxValue key,
                               ZxValue record, ZxValue reviver, size_t depth) {
  if (depth > 513) {
    numeric_range_error(r, "JSON reviver nesting exceeds 512");
  }
  ZxValue live[] = {holder, key, record, zx_void(), zx_void(), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 7};
  r->roots = &roots;
  ZxValue value = live[3] = zx_get(r, holder, key);
  ZxValue info = record.type == ZX_ARRAY && same_value(record.heap->items[0], value)
                     ? record.heap->items[1]
                     : zx_void();
  if (proxy_object(value)) {
    size_t length;
    int array = zx_json_array_length(r, value, &length);
    if (!array) {
      live[4] = builtin_call(r, 21, &value, 1);
      length = live[4].heap->length;
    }
    for (size_t i = 0; i < length; ++i) {
      ZxValue child = live[5] =
          array ? zx_text(r, zx_number(i)) : live[4].heap->items[i];
      ZxValue entry = raw_field(r, info, child);
      live[6] = revive_property(r, value, child, entry, reviver, depth + 1);
      if (live[6].type == ZX_VOID) {
        ZxValue args[] = {value, child};
        reflection_builtin(r, ZX_BUILTIN_REFLECT_DELETE, args, 2);
      } else {
        ZxValue keys[] = {zx_utf8(r, "value"), zx_utf8(r, "writable"),
                          zx_utf8(r, "enumerable"), zx_utf8(r, "configurable")};
        ZxValue values[] = {live[6], zx_boolean(1), zx_boolean(1), zx_boolean(1)};
        ZxValue spec = zx_object(r, keys, values, 4);
        apply_descriptor(r, value, child, spec);
      }
    }
  }
  live[6] = zx_object(r, NULL, NULL, 0);
  if (info.type == ZX_STRING) {
    put_field(r, live[6], zx_utf8(r, "source"), info);
  }
  ZxValue args[] = {key, value, live[6]};
  ZxValue result = invoke_with_receiver(r, reviver, holder, args, 3);
  r->roots = roots.parent;
  return result;
}

ZxValue zx_json_revive(ZxRuntime *r, ZxValue value, ZxValue record, ZxValue reviver) {
  ZxValue key = zx_utf8(r, "");
  ZxValue holder = zx_object(r, &key, &value, 1);
  return revive_property(r, holder, key, record, reviver, 0);
}

ZxValue zx_json_raw_text(ZxValue value) {
  return value.type == ZX_OBJECT && value.heap->builtin == ZX_JSON_RAW
             ? value.heap->items[0]
             : zx_void();
}

static ZxValue json_is_raw(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)r;
  (void)fn;
  return zx_boolean(n && zx_json_raw_text(args[0]).type == ZX_STRING);
}

static int json_space(uint16_t ch) {
  return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

static ZxValue json_raw(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  ZxValue source = zx_text(r, n ? args[0] : zx_void());
  size_t length = source.heap->length;
  const uint16_t *text = source.heap->text;
  if (!length || json_space(text[0]) || json_space(text[length - 1]) ||
      text[0] == '[' || text[0] == '{') {
    ZxValue message = zx_utf8(r, "expected a raw JSON primitive");
    zx_throw(r, error_new(r, ZX_BUILTIN_SYNTAX_ERROR, &message, 1));
  }
  zx_json_parse(r, source, 0);
  ZxValue key = zx_utf8(r, "rawJSON");
  ZxValue result = zx_object(r, &key, &source, 1);
  result.heap->builtin = ZX_JSON_RAW;
  ObjectIndex *info = object_info(r, result);
  info->prototype = zx_null();
  info->fixed = 1;
  save_state(r, result, key, (PropertyState){.flags = PROP_ENUM});
  return result;
}
