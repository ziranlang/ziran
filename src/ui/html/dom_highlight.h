/* A Highlight retains the actual ranges, including live boundaries. Each CSS
 * namespace owns a registry, whose insertion order is independent of priority. */
enum { HL_PRIORITY = 4, HL_TYPE, HL_COUNT };

static ZxValue highlight_ctor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Highlight requires new");
}

static ZxValue construct_highlight(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  ZxValue data[] = {zx_array(r, NULL, 0), zx_array(r, NULL, 0),
                    zx_number(0),         zx_number(0),
                    zx_number(0),         zx_utf8(r, "highlight")};
  ZxRoots keep = {r->roots, data, HL_COUNT};
  r->roots = &keep;
  for (size_t i = 0; i < args.heap->length; i++) {
    ZxValue range = args.heap->items[i];
    if (list_class(range) != DOM_RANGE && list_class(range) != STATIC_RANGE) {
      dom_exception(r, "TypeError", "Expected an AbstractRange");
    }
    ordered_set_method(r, data, zx_void(), "add", &range, 1, 1);
  }
  ZxValue result =
      webidl_instance(r, HOST_HIGHLIGHT_KEY, "Highlight", zx_array(r, data, HL_COUNT),
                      field(r, ctor, "prototype"));
  r->roots = keep.parent;
  return result;
}

static ZxValue highlight_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  ZxValue state = webidl_state(r, a[0], HOST_HIGHLIGHT_KEY);
  if (args[0].type != ZX_NUMBER) {
    return ordered_set_member(r, args, state, HOST_HIGHLIGHT_KEY);
  }
  int slot = (int)args[0].number;
  ZxValue *s = state.heap->items;
  if (args[1].heap->length > 1) {
    if (slot == HL_PRIORITY) {
      double n = webidl_uint32(r, a[1]);
      s[slot] = zx_number(n > INT32_MAX ? n - 4294967296.0 : n);
    } else {
      if (zx_is_symbol(a[1])) {
        dom_exception(r, "TypeError", "Expected a highlight type");
      }
      ZxValue type = zx_text(r, a[1]);
      if (zx_same_value(type, zx_utf8(r, "highlight")) ||
          zx_same_value(type, zx_utf8(r, "grammar-error")) ||
          zx_same_value(type, zx_utf8(r, "spelling-error"))) {
        s[slot] = type;
      }
    }
  }
  return s[slot];
}

static ZxValue highlight_registry_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                         size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  ZxValue state = webidl_state(r, a[0], HOST_HIGHLIGHT_REGISTRY_KEY);
  ZxValue *s = state.heap->items, keys = s[0], values = s[4];
  char op[64];
  member_name(args[0], op);
  if (token_in("size keys values entries forEach", op)) {
    return ordered_iteration(r, args, state, values);
  }
  if (!strcmp(op, "clear")) {
    keys.heap->length = s[1].heap->length = values.heap->length = 0;
    s[3].number++;
    return zx_void();
  }
  int assign = !strcmp(op, "set");
  if (args[1].heap->length < (assign ? 3u : 2u) || zx_is_symbol(a[1])) {
    dom_exception(r, "TypeError", "Expected a highlight name and value");
  }
  ZxValue key = zx_text(r, a[1]);
  size_t i = 0;
  while (i < keys.heap->length && !zx_same_value(key, keys.heap->items[i])) {
    i++;
  }
  int found = i < keys.heap->length;
  if (assign) {
    webidl_state(r, a[2], HOST_HIGHLIGHT_KEY);
    if (found) {
      values.heap->items[i] = a[2];
    } else {
      push(r, keys, key);
      push(r, s[1], zx_number(++s[2].number));
      push(r, values, a[2]);
    }
    return a[0];
  }
  if (!strcmp(op, "get")) {
    return found ? values.heap->items[i] : zx_void();
  }
  if (found && !strcmp(op, "delete")) {
    remove_index(keys, i);
    remove_index(s[1], i);
    remove_index(values, i);
  }
  return zx_boolean(found);
}

static void highlight_globals(ZxRuntime *r, ZxValue fields, ZxValue css) {
  ZxValue ctor = zx_native_closure(r, highlight_ctor, NULL, 0);
  put(r, fields, "Highlight", ctor);
  give_prototype(r, ctor, zx_utf8(r, "Highlight"));
  ZxValue proto = field(r, ctor, "prototype");
  ordered_set_prototype(r, proto, highlight_member);
  om_accessor(r, proto, "priority", highlight_member, HL_PRIORITY, 1);
  om_accessor(r, proto, "type", highlight_member, HL_TYPE, 1);
  ZxValue map = webidl_interface(r, fields, "HighlightRegistry");
  webidl_accessor(r, map, "size", highlight_registry_member, zx_utf8(r, "size"));
  const char *names[] = {"clear", "set", "get", "has", "delete"};
  for (int i = 0; i < 5; i++) {
    om_method(r, map, names[i], highlight_registry_member, zx_utf8(r, names[i]),
              i == 0   ? 0
              : i == 1 ? 2
                       : 1);
  }
  om_iterable(r, map, highlight_registry_member, 1);
  ZxValue data[] = {zx_array(r, NULL, 0), zx_array(r, NULL, 0), zx_number(0),
                    zx_number(0), zx_array(r, NULL, 0)};
  ZxValue registry = webidl_instance(r, HOST_HIGHLIGHT_REGISTRY_KEY,
                                     "HighlightRegistry", zx_array(r, data, 5), map);
  define_with(r, css, zx_utf8(r, "highlights"), property_of(r, registry, 0, 1));
}
