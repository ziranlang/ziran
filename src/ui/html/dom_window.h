/* A Window is owned by the active document. The accessor keeps expando
 * properties separate from named elements, which follow tree mutations. */
static ZxValue option_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  Node *node = create_element(r, zx_utf8(r, "option"));
  if (count && args[0].type != ZX_VOID) {
    replace_content(r, node, args[0], 0);
  }
  if (count > 1 && args[1].type != ZX_VOID) {
    write_attribute(r, node, "value", args[1], 0);
  }
  if (count > 2 && zx_truth(args[2])) {
    write_attribute(r, node, "selected", zx_utf8(r, ""), 0);
  }
  node->checked = zx_boolean(count > 3 && zx_truth(args[3]));
  return node->self;
}

static ZxValue window_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue fields = fn.heap->items[1];
  char name[64];
  member_name(args[1], name);
  if (count == 3) {
    zx_set(r, fields, args[1], args[2]);
    return zx_void();
  }
  if (token_in("window self globalThis frames", name)) {
    return args[0];
  }
  if (!strcmp(name, "document")) {
    return doc->self;
  }
  if (!strcmp(name, "frameElement")) {
    return doc->frame.type == ZX_VOID ? zx_null() : doc->frame;
  }
  if (!strcmp(name, "parent") || !strcmp(name, "top")) {
    while (doc->frame.type == ZX_USERDATA) {
      doc = tree_root(unwrap(doc->frame));
      if (!strcmp(name, "parent")) {
        break;
      }
    }
    return doc->window;
  }
  if (token_in("innerWidth innerHeight", name)) {
    return zx_number(viewport_size(r, doc, !strcmp(name, "innerWidth")));
  }
  ZxValue result = zx_get(r, fields, args[1]);
  if (result.type != ZX_VOID) {
    return result;
  }
  ZxValue named = query(r, doc, name, 1, 0);
  return named.type == ZX_NULL ? zx_void() : named;
}

static void create_window(ZxRuntime *r, Node *doc) {
  static const ZxClass cls = {"Window", NULL, NULL};
  ZxValue fields = zx_object(r, NULL, NULL, 0);
  ZxValue captures[] = {doc->self, fields};
  doc->window =
      zx_userdata(r, &cls, NULL, zx_native_closure(r, window_access, captures, 2));
  put(r, fields, "getComputedStyle", zx_native_closure(r, computed_style, NULL, 0));
  put(r, fields, "matchMedia", zx_native_closure(r, match_media, &doc->self, 1));
  put(r, fields, "Option", zx_native_closure(r, option_constructor, NULL, 0));
  ZxValue css = zx_object(r, NULL, NULL, 0);
  put(r, css, "supports", zx_native_closure(r, supports_css, NULL, 0));
  put(r, fields, "CSS", css);
}
