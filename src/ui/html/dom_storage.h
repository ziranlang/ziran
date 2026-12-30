/* Each native browsing session owns separate local and session maps. A
 * same-origin frame receives a new Storage wrapper around the shared map. */
/* Walk the live browsing contexts, not a permanent listener list, so removed
 * frames do not stay alive. Identity of the backing map separates storage areas. */
static const ZxClass web_storage_class = {"Storage", NULL, NULL};

static void storage_notify(ZxRuntime *r, Node *doc, ZxValue fn, ZxValue key,
                           ZxValue old, ZxValue value) {
  ZxValue *args = fn.heap->items;
  Node *source = unwrap(args[2]);
  if (doc->closed || doc->window.type != ZX_USERDATA) {
    return;
  }
  if (doc != source && !doc->opaque_origin) {
    ZxValue fields = doc->window.heap->items[0].heap->items[1];
    ZxValue area = zx_get(r, fields, args[3]);
    if (area.type == ZX_USERDATA && area.heap->userdata_class == &web_storage_class &&
        area.heap->items[0].heap->items[0].heap == args[0].heap) {
      ZxValue e = new_event(r, "StorageEvent", "storage");
      set_part(r, e, "url", document_url(r, source));
      set_part(r, e, "storageArea", area);
      set_part(r, e, "key", key);
      set_part(r, e, "oldValue", old);
      set_part(r, e, "newValue", value);
      ZxValue pair[] = {doc->window, e};
      document_task(r, doc->self, zx_native_closure(r, deliver_message, pair, 2),
                    zx_array(r, NULL, 0), 0, 0, 0);
    }
  }
  for (Node *n = first(doc); n; n = following(doc, n)) {
    if (element_in(n, "iframe frame") && n->content.type == ZX_USERDATA) {
      storage_notify(r, unwrap(n->content), fn, key, old, value);
    }
  }
}

static void storage_change(ZxRuntime *r, ZxValue fn, ZxValue key, ZxValue value) {
  ZxValue *map = fn.heap->items[0].heap->items, old = zx_null();
  if (key.type == ZX_NULL) {
    if (!map[0].heap->length) {
      return;
    }
    map[0] = zx_object(r, NULL, NULL, 0);
  } else {
    if (zx_has(r, map[0], key)) {
      old = zx_get(r, map[0], key);
    }
    if (zx_same_value(old, value)) {
      return;
    }
    if (value.type == ZX_NULL) {
      zx_object_delete(r, map[0], key);
    } else {
      zx_set(r, map[0], key, value);
    }
  }
  Node *root = unwrap(fn.heap->items[2]);
  while (root->frame.type == ZX_USERDATA) {
    Node *owner = tree_root(unwrap(root->frame));
    if (owner->html.type != HTML_DOCUMENT) {
      return;
    }
    root = owner;
  }
  ZxValue live[] = {key, old, value};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  storage_notify(r, root, fn, key, old, value);
  r->roots = roots.parent;
}

static ZxValue storage_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  ZxValue data = fn.heap->items[0].heap->items[0];
  char method[64];
  member_name(fn.heap->items[1], method);
  if (!strcmp(method, "clear")) {
    storage_change(r, fn, zx_null(), zx_null());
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
    storage_change(r, fn, key, zx_text(r, args[1]));
  } else {
    storage_change(r, fn, key, zx_null());
  }
  return zx_void();
}

/* The members of Storage.prototype. ARGS[0] is a name, and the first item of ARGS[1] is
 * the object. */
static ZxValue storage_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue self = args[1].heap->items[0];
  if (self.type != ZX_USERDATA || self.heap->userdata_class != &web_storage_class) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  ZxValue *area = self.heap->items[0].heap->items;
  if (zx_same_value(args[0], zx_utf8(r, "length"))) {
    return zx_number((double)area[0].heap->items[0].heap->length);
  }
  ZxValue captures[] = {area[0], args[0], area[2], area[3]};
  return storage_method(r, zx_native_closure(r, storage_method, captures, 4),
                        args[1].heap->items + 1, args[1].heap->length - 1);
}

static ZxValue storage_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  ZxValue data = fn.heap->items[0].heap->items[0];
  if (zx_is_symbol(args[1])) {
    return zx_void(); /* The class has it. */
  }
  ZxValue key = zx_text(r, args[1]);
  if (count == 3) {
    storage_change(r, fn, key, zx_text(r, args[2]));
    return zx_void();
  }
  if (zx_same_value(key, zx_utf8(r, "length"))) {
    return zx_number((double)data.heap->length);
  }
  /* The members of the class come before a stored value of the same name. */
  ZxValue method = zx_get(r, fn.heap->items[1], key);
  return method.type == ZX_VOID ? zx_get(r, data, key) : method;
}

static void init_storage(ZxRuntime *r, Node *doc, ZxValue fields, const char *name) {

  if (doc->opaque_origin) {
    return;
  }
  ZxValue shared = zx_void();
  if (!doc->isolated && doc->frame.type == ZX_USERDATA) {
    Node *owner = tree_root(unwrap(doc->frame));
    if (!owner->isolated) {
      ZxValue parent_store = field(r, owner->window, name);
      if (parent_store.type == ZX_USERDATA &&
          parent_store.heap->userdata_class == &web_storage_class) {
        shared = parent_store.heap->items[0].heap->items[0];
      }
    }
  }
  if (shared.type == ZX_VOID) {
    ZxValue values = zx_object(r, NULL, NULL, 0);
    shared = zx_array(r, &values, 1);
  }
  ZxValue proto = class_prototype(r, fields, "Storage");
  if (proto.type != ZX_OBJECT) {
    proto = webidl_interface(r, fields, "Storage");
    const char *const names[] = {"getItem", "removeItem", "key", "clear", "setItem"};
    for (int i = 0; i < 5; i++) {
      om_method(r, proto, names[i], storage_member, zx_utf8(r, names[i]),
                i == 4 ? 2 : i != 3);
    }
    webidl_accessor(r, proto, "length", storage_member, zx_utf8(r, "length"));
  }
  ZxValue captures[] = {shared, proto, doc->self, zx_utf8(r, name)};
  ZxValue area = zx_userdata(r, &web_storage_class, NULL,
                             zx_native_closure(r, storage_access, captures, 4));
  link_parent(r, area, proto);
  put(r, fields, name, area);
}
