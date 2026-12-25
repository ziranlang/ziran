/* A rectangle owns four unrestricted doubles. The edges are computed on each
 * read, including for negative dimensions. Keep the state off the property
 * list so that a snapshot can be extended without exposing its storage. */
enum {
  RECT_X,
  RECT_Y,
  RECT_WIDTH,
  RECT_HEIGHT,
  RECT_TOP,
  RECT_RIGHT,
  RECT_BOTTOM,
  RECT_LEFT,
  RECT_FIELDS
};

static const char *const rect_names[] = {"x",   "y",     "width",  "height",
                                         "top", "right", "bottom", "left"};
static int node_class_named(const char *);

static ZxValue make_rect(ZxRuntime *r, Node *doc, int writable, ZxValue *values) {
  const char *name = writable ? "DOMRect" : "DOMRectReadOnly";
  ZxValue proto = node_prototype(r, doc, node_class_named(name));
  ZxValue args[] = {zx_void(), host_state(r).heap->items[HOST_RECT_KEY],
                    zx_utf8(r, name), zx_array(r, values, 4), proto};
  push(r, args[3], zx_boolean(writable));
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 5);
}

static ZxValue *rect_state(ZxRuntime *r, ZxValue receiver, int writable) {
  ZxValue args[] = {receiver, host_state(r).heap->items[HOST_RECT_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
  if (state.type != ZX_ARRAY || (writable && !zx_truth(state.heap->items[4]))) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return state.heap->items;
}

static ZxValue rect_value(ZxValue *v, int slot) {
  if (slot < 4) {
    return v[slot];
  }
  int axis = slot == RECT_TOP || slot == RECT_BOTTOM;
  double start = v[axis].number, end = start + v[axis + 2].number;
  if (isnan(end)) {
    return zx_number(end);
  }
  return zx_number(slot == RECT_TOP || slot == RECT_LEFT ? fmin(start, end)
                                                         : fmax(start, end));
}

static ZxValue rect_get(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  /* The mutable prototype redeclares its four getters with a narrower brand. */
  int slot = (int)args[0].number;
  return rect_value(rect_state(r, args[1].heap->items[0], slot >= RECT_FIELDS),
                    slot % RECT_FIELDS);
}

static int rect_symbol_or_bigint(ZxValue value) {
  return zx_is_symbol(value) || (value.type == ZX_USERDATA &&
                                 !strcmp(value.heap->userdata_class->name, "BigInt"));
}

static ZxValue rect_number(ZxRuntime *r, ZxValue value) {
  if (rect_symbol_or_bigint(value)) {
    dom_exception(r, "TypeError", "Cannot convert to a double.");
  }
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1);
}

static ZxValue rect_set(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *v = rect_state(r, args[1].heap->items[0], 1);
  ZxValue value = args[1].heap->length > 1 ? args[1].heap->items[1] : zx_void();
  v[(int)args[0].number] = rect_number(r, value);
  return zx_void();
}

static ZxValue rect_json(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *v = rect_state(r, args[1].heap->items[0], 0);
  ZxValue object = zx_object(r, NULL, NULL, 0);
  for (int i = 0; i < RECT_FIELDS; i++) {
    put(r, object, rect_names[i], rect_value(v, i));
  }
  return object;
}

static ZxValue rect_init(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count,
                         int dictionary) {
  ZxValue init = dictionary && count ? args[0] : zx_void(), values[4];
  if (rect_symbol_or_bigint(init) || init.type == ZX_BOOLEAN ||
      init.type == ZX_NUMBER || init.type == ZX_STRING) {
    dom_exception(r, "TypeError", "Expected a DOMRectInit dictionary.");
  }
  /* Web IDL reads dictionary members in lexicographic order. */
  const int order[] = {RECT_HEIGHT, RECT_WIDTH, RECT_X, RECT_Y};
  for (int i = 0; i < 4; i++) {
    int slot = dictionary ? order[i] : i;
    ZxValue value = zx_void();
    if (dictionary) {
      if (init.type != ZX_VOID && init.type != ZX_NULL) {
        value = field(r, init, rect_names[slot]);
      }
    } else if ((size_t)i < count) {
      value = args[i];
    }
    values[slot] = value.type == ZX_VOID ? zx_number(0) : rect_number(r, value);
  }
  return make_rect(r, unwrap(fn.heap->items[0]), zx_truth(fn.heap->items[1]), values);
}

static ZxValue new_rect(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Please use the 'new' operator.");
}

static ZxValue rect_from(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  return rect_init(r, fn, args, count, 1);
}

static void rect_members(ZxRuntime *r, ZxValue type, ZxValue proto, int writable) {
  ZxValue from = zx_native_closure(r, rect_from, type.heap->items, 2);
  define_hidden(r, from, "name", zx_utf8(r, "fromRect"), 0);
  define_with(r, type, zx_utf8(r, "fromRect"), property_of(r, from, 1, 1));
  for (int i = 0; i < (writable ? 4 : RECT_FIELDS); i++) {
    ZxValue desc = zx_object(r, NULL, NULL, 0);
    char title[24];
    snprintf(title, sizeof title, "get %s", rect_names[i]);
    put(r, desc, "get",
        receiver_function(r, rect_get, zx_number(i + RECT_FIELDS * writable), title,
                          0));
    if (writable) {
      title[0] = 's';
      put(r, desc, "set", receiver_function(r, rect_set, zx_number(i), title, 1));
    }
    put(r, desc, "enumerable", zx_boolean(1));
    put(r, desc, "configurable", zx_boolean(1));
    define_with(r, proto, zx_utf8(r, rect_names[i]), desc);
  }
  if (!writable) {
    ZxValue method = receiver_function(r, rect_json, zx_void(), "toJSON", 0);
    define_with(r, proto, zx_utf8(r, "toJSON"), property_of(r, method, 1, 1));
  }
}
