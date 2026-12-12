/* Each native browsing session owns separate local and session maps. A
 * same-origin frame receives a new Storage wrapper around the shared map. */
static ZxValue storage_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  ZxValue data = fn.heap->items[0].heap->items[0];
  char method[64];
  member_name(fn.heap->items[1], method);
  if (!strcmp(method, "clear")) {
    fn.heap->items[0].heap->items[0] = zx_object(r, NULL, NULL, 0);
    return zx_void();
  }
  if (count < (size_t)(!strcmp(method, "setItem") ? 2 : 1)) {
    dom_exception(r, "TypeError", "missing Storage method argument");
  }
  if (!strcmp(method, "key")) {
    double index = args[0].type == ZX_NUMBER
                       ? args[0].number
                       : zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), args, 1).number;
    index = isfinite(index) ? fmod(trunc(index), 4294967296.0) : 0;
    return index >= 0 && index < data.heap->length ? data.heap->keys[(size_t)index]
                                                   : zx_null();
  }
  ZxValue key = zx_text(r, args[0]);
  if (!strcmp(method, "getItem")) {
    ZxValue result = zx_get(r, data, key);
    return result.type == ZX_VOID ? zx_null() : result;
  }
  if (!strcmp(method, "setItem")) {
    zx_set(r, data, key, zx_text(r, args[1]));
  } else {
    zx_object_delete(r, data, key);
  }
  return zx_void();
}

static ZxValue storage_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  ZxValue data = fn.heap->items[0].heap->items[0];
  ZxValue key = zx_text(r, args[1]);
  if (count == 3) {
    zx_set(r, data, key, zx_text(r, args[2]));
    return zx_void();
  }
  if (zx_truth(zx_binary(r, 6, key, zx_utf8(r, "length")))) {
    return zx_number((double)data.heap->length);
  }
  ZxValue method = zx_get(r, fn.heap->items[1], key);
  return method.type == ZX_VOID ? zx_get(r, data, key) : method;
}

static void init_storage(ZxRuntime *r, Node *doc, ZxValue fields, const char *name) {
  static const ZxClass cls = {"Storage", NULL, NULL};
  if (doc->opaque_origin) {
    return;
  }
  ZxValue shared = zx_void();
  if (!doc->isolated && doc->frame.type == ZX_USERDATA) {
    Node *owner = tree_root(unwrap(doc->frame));
    if (!owner->isolated) {
      ZxValue parent_store = field(r, owner->window, name);
      if (parent_store.type == ZX_USERDATA &&
          parent_store.heap->userdata_class == &cls) {
        shared = parent_store.heap->items[0].heap->items[0];
      }
    }
  }
  if (shared.type == ZX_VOID) {
    ZxValue values = zx_object(r, NULL, NULL, 0);
    shared = zx_array(r, &values, 1);
  }
  ZxValue methods = zx_object(r, NULL, NULL, 0);
  const char *const names[] = {"getItem", "setItem", "removeItem", "clear", "key"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    ZxValue pair[] = {shared, zx_utf8(r, names[i])};
    zx_set(r, methods, pair[1], zx_native_closure(r, storage_method, pair, 2));
  }
  ZxValue captures[] = {shared, methods};
  put(r, fields, name,
      zx_userdata(r, &cls, NULL, zx_native_closure(r, storage_access, captures, 2)));
}
