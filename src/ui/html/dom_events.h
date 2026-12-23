/* Event properties hold ZX callbacks. Mark the dispatch path before entering
 * application code, since a callback may detach a subtree or trigger GC. */
static int supports_handler(Node *node, const char *name) {
  if (token_in("onfullscreenchange onfullscreenerror", name)) {
    return 1;
  }
  HtmlAttribute attr = {.name = name};
  return html_event_handler(&node->html, &attr).target != HTML_NO_HANDLER;
}

/* Body and frameset forward their Window-only handler properties to the
 * active Window's field store, which is also where dispatch reads them. */
static int window_handler(Node *node, const char *name) {
  HtmlAttribute attr = {.name = name};
  return html_event_handler(&node->html, &attr).target == HTML_WINDOW_HANDLER;
}

static ZxValue window_handler_store(Node *node) {
  Node *doc = tree_root(node);
  if (doc->html.type != HTML_DOCUMENT || doc->window.type != ZX_USERDATA) {
    return zx_void();
  }
  ZxValue accessor = doc->window.heap->items[0];
  if (accessor.type != ZX_FUNCTION || accessor.heap->length < 2) {
    return zx_void();
  }
  return accessor.heap->items[1];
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

#include "dom_event_target.h"

static int fire_event(ZxRuntime *r, Node *node, const char *handler, int bubbles,
                      int cancelable) {
  ZxValue event = new_event(r, !strcmp(handler, "onclick") ? "PointerEvent" : "Event",
                            zx_utf8(r, handler + 2), zx_void());
  put(r, event, "bubbles", zx_boolean(bubbles));
  put(r, event, "cancelable", zx_boolean(cancelable));
  ZxValue dispatch = listener_method(r, node->self, node->listeners, "dispatchEvent");
  int reset = !strcmp(handler, "onreset");
  if (reset) {
    node->resetting = 1;
  }
  ZxValue result;
  int ok = zx_protected_call(r, dispatch, &event, 1, &result);
  if (reset) {
    node->resetting = 0;
  }
  if (!ok) {
    zx_throw(r, result);
  }
  return zx_truth(result);
}

static int outside_modal(Node *);
static void activate_popover(ZxRuntime *, Node *);

static int focusable(Node *node) {
  if (outside_modal(node) || disabled(node) ||
      (element_in(node, "input") && !strcmp(input_type(node), "hidden"))) {
    return 0;
  }
  for (Node *p = node; p; p = parent(p)) {
    if (attribute(p, "inert") || attribute(p, "hidden") ||
        (attribute(p, "popover") && !p->popover_open) ||
        (element_in(p, "dialog") && !attribute(p, "open"))) {
      return 0;
    }
  }
  return attribute(node, "tabindex") || editable(node) ||
         element_in(node, "input select textarea button iframe object dialog") ||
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

static ZxValue request_submit(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static int submit_button(Node *node) {
  if (element_in(node, "input")) {
    return token_in("submit image", input_type(node));
  }
  if (!element_in(node, "button")) {
    return 0;
  }
  const char *type = attribute(node, "type");
  return !type || (strcasecmp(type, "reset") && strcasecmp(type, "button"));
}

/* The element that a click on NODE is for: NODE itself or the nearest around it that
 * does something. */
static Node *click_target(Node *node) {
  for (Node *p = node; p; p = parent(p)) {
    if (element_in(p, "input button label") ||
        (element_in(p, "a area") && attribute(p, "href")) ||
        (element_in(p, "summary") && element_in(parent(p), "details"))) {
      return p;
    }
  }
  return node;
}

static void activate(ZxRuntime *, Node *);

static ZxValue dispatch_click(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  Node *clicked = unwrap(args[0]), *node = click_target(clicked);
  if (element_in(node, "input button") && disabled(node)) {
    node = clicked;
  }
  int checkbox = element_in(node, "input") && !strcmp(input_type(node), "checkbox"),
      radio = element_in(node, "input") && !strcmp(input_type(node), "radio");
  ZxValue previous = node->checked;
  Node *rival = NULL;
  int changes = checkbox || (radio && !is_checked(node));
  while (radio && changes && (rival = radio_rival(node, rival)) && !is_checked(rival)) {
  }
  if (changes) {
    set_checked(node, !is_checked(node));
  }
  if (!fire_event(r, clicked, "onclick", 1, 1)) {
    if (changes) {
      node->checked = previous;
    }
    if (changes && rival) {
      rival->checked = zx_boolean(1);
    }
  } else if (element_in(node, "a area") && attribute(node, "href") &&
             attribute(node, "href")[0] == '#') {
    Node *owner = tree_root(node);
    if (owner->html.type != HTML_DOCUMENT) {
      owner = unwrap(host_state(r).heap->items[0]);
    }
    if (owner->window.type == ZX_USERDATA) {
      ZxValue url =
          resolve_url(r, zx_utf8(r, attribute(node, "href")), document_base(r, owner));
      navigate_fragment(r, owner, url);
    }
  } else if (element_in(node, "a area") && attribute(node, "href") &&
             attribute(node, "ping") && tree_root(node)->window.type == ZX_USERDATA) {
    hyperlink_audit(r, node);
  } else if (changes && tree_root(node)->html.type == HTML_DOCUMENT) {
    fire_event(r, node, "oninput", 1, 0);
    fire_event(r, node, "onchange", 1, 0);
  } else if (element_in(node, "label")) {
    Node *control = label_control(node);
    if (control) {
      activate(r, control);
    }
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
  } else if (element_in(node, "input button") && attribute(node, "popovertarget") &&
             !(submit_button(node) && form_owner(node))) {
    activate_popover(r, node);
  } else if (submit_button(node) && form_owner(node)) {
    Node *form = form_owner(node);
    zx_call(r, zx_native_closure(r, request_submit, &form->self, 1), &node->self, 1);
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
