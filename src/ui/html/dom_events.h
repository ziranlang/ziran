/* Event properties hold ZX callbacks. Mark the dispatch path before entering
 * application code, since a callback may detach a subtree or trigger GC. */
static int supports_handler(Node *node, const char *name) {
  HtmlAttribute attr = {.name = name};
  return html_event_handler(&node->html, &attr).target == HTML_ELEMENT_HANDLER;
}

static ZxValue cancel_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  ZxValue event = fn.heap->items[0];
  if (zx_truth(zx_get(r, event, zx_utf8(r, "cancelable")))) {
    zx_set(r, event, zx_utf8(r, "defaultPrevented"), zx_boolean(1));
  }
  return zx_void();
}

static int fire_event(ZxRuntime *r, Node *node, const char *handler, int bubbles,
                      int cancelable) {
  ZxValue path = zx_array(r, NULL, 0), event = zx_object(r, NULL, NULL, 0);
  for (Node *n = node; n; n = parent(n)) {
    push(r, path, n->self);
    if (!bubbles) {
      break;
    }
  }
  ZxValue key = zx_utf8(r, handler), current = zx_utf8(r, "currentTarget");
  ZxValue prevented = zx_utf8(r, "defaultPrevented");
  zx_set(r, event, zx_utf8(r, "target"), node->self);
  zx_set(r, event, zx_utf8(r, "type"), zx_utf8(r, handler + 2));
  zx_set(r, event, zx_utf8(r, "cancelable"), zx_boolean(cancelable));
  zx_set(r, event, zx_utf8(r, "bubbles"), zx_boolean(bubbles));
  zx_set(r, event, prevented, zx_boolean(0));
  zx_set(r, event, zx_utf8(r, "preventDefault"),
         zx_native_closure(r, cancel_event, &event, 1));
  ZxValue live[] = {path, event, key, current, prevented};
  ZxRoots roots = {r->roots, live, 5};
  r->roots = &roots;
  int reset = !strcmp(handler, "onreset");
  if (reset) {
    node->resetting = 1;
  }
  for (size_t i = 0; i < path.heap->length; i++) {
    Node *owner = unwrap(path.heap->items[i]);
    if (owner->handlers.type != ZX_OBJECT) {
      continue;
    }
    ZxValue callback = zx_get(r, owner->handlers, key);
    if (callback.type == ZX_FUNCTION) {
      zx_set(r, event, current, owner->self);
      ZxValue result;
      if (!zx_protected_call(r, callback, &event, 1, &result)) {
        zx_set(r, event, current, zx_null());
        if (reset) {
          node->resetting = 0;
        }
        r->roots = roots.parent;
        zx_throw(r, result);
      }
      if (cancelable && result.type == ZX_BOOLEAN && !zx_truth(result)) {
        zx_set(r, event, prevented, zx_boolean(1));
      }
    }
  }
  if (reset) {
    node->resetting = 0;
  }
  zx_set(r, event, current, zx_null());
  r->roots = roots.parent;
  return !zx_truth(zx_get(r, event, prevented));
}

static int focusable(Node *node) {
  if (disabled(node) ||
      (element_in(node, "input") && !strcmp(input_type(node), "hidden"))) {
    return 0;
  }
  for (Node *p = node; p; p = parent(p)) {
    if (attribute(p, "inert") || attribute(p, "hidden") ||
        (element_in(p, "dialog") && !attribute(p, "open"))) {
      return 0;
    }
  }
  return attribute(node, "tabindex") || editable(node) ||
         element_in(node, "input select textarea button iframe object") ||
         (element_in(node, "a area") && attribute(node, "href")) ||
         (element_in(node, "summary") && element_in(parent(node), "details"));
}

static void focus_node(ZxRuntime *r, Node *node, int focus) {
  Node *doc = tree_root(node);
  if (doc->html.type != HTML_DOCUMENT || (focus && !focusable(node))) {
    return;
  }
  Node *old = zx_userdata_data(doc->focus, &node_class);
  if ((old == node) == focus) {
    return;
  }
  doc->focus = zx_void();
  if (old) {
    fire_event(r, old, "onblur", 0, 0);
  }
  if (focus && doc->focus.type == ZX_VOID && tree_root(node) == doc &&
      focusable(node)) {
    doc->focus = node->self;
    fire_event(r, node, "onfocus", 0, 0);
  }
}

static ZxValue dispatch_click(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  Node *node = unwrap(args[0]);
  int checkbox = element_in(node, "input") && !strcmp(input_type(node), "checkbox");
  ZxValue previous = node->checked;
  if (checkbox) {
    node->checked = zx_boolean(!is_checked(node));
  }
  if (!fire_event(r, node, "onclick", 1, 1)) {
    if (checkbox) {
      node->checked = previous;
    }
  } else if (element_in(node, "a area") && attribute(node, "href") &&
             attribute(node, "href")[0] == '#' &&
             tree_root(node)->window.type == ZX_USERDATA) {
    navigate_fragment(r, tree_root(node), link_part(r, node, "href"));
  } else if (checkbox && tree_root(node)->html.type == HTML_DOCUMENT) {
    fire_event(r, node, "oninput", 1, 0);
    fire_event(r, node, "onchange", 1, 0);
  } else if (element_in(node, "summary") && element_in(parent(node), "details")) {
    Node *details = parent(node);
    Node *summary = first(details);
    while (summary && !element_in(summary, "summary")) {
      summary = next(summary);
    }
    if (summary == node) {
      write_attribute(r, details, "open", zx_utf8(r, ""),
                      attribute(details, "open") != NULL);
    }
  } else if (element_in(node, "input button") && attribute(node, "type") &&
             !strcasecmp(attribute(node, "type"), "reset")) {
    Node *form = form_owner(node);
    if (form) {
      zx_call(r, read_control(r, form, "reset"), NULL, 0);
    }
  }
  return zx_void();
}

static void activate(ZxRuntime *r, Node *node) {
  if (node->clicking ||
      (element_in(node, "button input select textarea") && disabled(node))) {
    return;
  }
  node->clicking = 1;
  /* Restore the recursion guard even when a nested handler raises. */
  ZxValue result;
  int ok = zx_protected_call(r, zx_native_closure(r, dispatch_click, NULL, 0),
                             &node->self, 1, &result);
  node->clicking = 0;
  if (!ok) {
    zx_throw(r, result);
  }
}
