/* The standalone DOM host has no touch input provider. This and an insecure page
 * limit event properties, not explicit listeners or synthetic events. */
enum { DOM_MAX_TOUCH_POINTS = 0 };

/* The address that the host gives the page of the program, as a server would for a
 * browser, or NULL. Without one the page has an opaque origin. */
static const char *host_address(void) {
  const char *address = getenv("ZIRAN_HTML_ADDRESS");
  return address && *address ? address : NULL;
}

static int secure_context(void) {
  const char *address = host_address();
  return address && (!strncmp(address, "https://", 8) ||
                     !strncmp(address, "http://127.0.0.1", 16) ||
                     !strncmp(address, "http://localhost", 16));
}

static int handler_exposed(const char *name) {
  if (!strcmp(name, "onpointerrawupdate")) {
    return secure_context();
  }
  if (token_in("ontouchstart ontouchmove ontouchend ontouchcancel", name)) {
    return DOM_MAX_TOUCH_POINTS > 0;
  }
  return 1;
}

/* Event types are case sensitive even though handler attributes are lowercase. */
static const char *handler_type(const char *name) {
  static const HtmlNode body = {.type = HTML_ELEMENT, .name = "body"};
  HtmlAttribute attr = {.name = name};
  HtmlHandler handler = html_event_handler(&body, &attr);
  return handler.event_type ? handler.event_type : name + 2;
}

/* Event properties hold ZX callbacks. Mark the dispatch path before entering
 * application code, since a callback may detach a subtree or trigger GC. */
static int supports_handler(Node *node, const char *name) {
  if (strncmp(name, "on", 2)) {
    return 0;
  }
  HtmlAttribute attr = {.name = name};
  if (node->html.type == HTML_DOCUMENT) {
    /* Document shares the global handlers of an ordinary element, without
     * body/frameset forwarding or media-specific handlers. */
    static const HtmlNode element = {.type = HTML_ELEMENT, .name = "div"};
    return token_in("onvisibilitychange onreadystatechange onpointerlockchange "
                    "onpointerlockerror",
                    name) ||
           (html_event_handler(&element, &attr).target == HTML_ELEMENT_HANDLER &&
            handler_exposed(name));
  }
  if (node->shadow_host.type == ZX_USERDATA && !strcmp(name, "onslotchange")) {
    return 1;
  }
  if (token_in("onfullscreenchange onfullscreenerror", name)) {
    return 1;
  }
  return html_event_handler(&node->html, &attr).target != HTML_NO_HANDLER &&
         handler_exposed(name);
}

/* Body and frameset forward their Window-only handler properties to the
 * active Window's field store, which is also where dispatch reads them. */
static int window_handler(Node *node, const char *name) {
  HtmlAttribute attr = {.name = name};
  return html_event_handler(&node->html, &attr).target == HTML_WINDOW_HANDLER;
}

static ZxValue node_window(Node *node) {
  Node *doc = tree_root(node);
  return doc->html.type == HTML_DOCUMENT ? doc->window : zx_void();
}

#include "dom_event_target.h"

/* Sends the event with the name of HANDLER, such as "onclick", without the "on". */
static int fire_event(ZxRuntime *r, Node *node, const char *handler, int bubbles,
                      int cancelable) {
  const char *type = handler + 2;
  ZxValue event = new_event(r, "Event", type);
  set_part(r, event, "bubbles", zx_boolean(bubbles));
  set_part(r, event, "cancelable", zx_boolean(cancelable));
  set_part(r, event, "composed", zx_boolean(!strcmp(type, "input")));
  int reset = !strcmp(type, "reset");
  node->resetting |= reset;
  int done = dispatch_event(r, node->self, event);
  if (reset) {
    node->resetting = 0;
  }
  return done;
}

static int outside_modal(Node *);
static void activate_popover(ZxRuntime *, Node *);
static void activate_command(ZxRuntime *, Node *);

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

/* Whether Tab reaches NODE. A negative tabindex leaves it to a click or to focus(). */
static int tab_reaches(Node *node) {
  const char *index = attribute(node, "tabindex");
  return focusable(node) && (!index || strtol(index, NULL, 10) >= 0);
}

/* Tells NODE that the focus comes from or goes to OTHER. */
static void focus_event(ZxRuntime *r, Node *node, const char *type, Node *other) {
  ZxValue event = new_event(r, "FocusEvent", type);
  set_part(r, event, "relatedTarget", handle(other));
  set_part(r, event, "view", node_window(node));
  set_part(r, event, "composed", zx_boolean(1));
  set_part(r, event, "bubbles", zx_boolean(!strncmp(type, "focus", 5) && type[5]));
  dispatch_event(r, node->self, event);
}

static Node *focus_destination(Node *node) {
  while (node->shadow.type == ZX_USERDATA && unwrap(node->shadow)->delegates_focus) {
    Node *root = unwrap(node->shadow);
    Node *child = first(root);
    while (child && (child->html.type != HTML_ELEMENT || !focusable(child))) {
      child = following(root, child);
    }
    if (!child) {
      return NULL;
    }
    node = child;
  }
  return node;
}

static void focus_with_ring(ZxRuntime *r, Node *node, int focus, int visible) {
  Node *doc = tree_root(node);
  while (doc->shadow_host.type == ZX_USERDATA) {
    doc = tree_root(unwrap(doc->shadow_host));
  }
  if (doc->html.type != HTML_DOCUMENT) {
    return;
  }
  Node *old = focus_leaf(doc);
  if (focus) {
    node = focus_destination(node);
    if (!node || old == node || !focusable(node)) {
      return;
    }
  } else if (!old ||
             (old != node && !zx_same_value(tree_root(node)->focus, node->self))) {
    return;
  }
  clear_tree_focus(doc);
  if (old) {
    focus_event(r, old, "blur", focus ? node : NULL);
    focus_event(r, old, "focusout", focus ? node : NULL);
  }
  if (focus && doc->focus.type == ZX_VOID && shadow_includes(doc, node) &&
      focusable(node)) {
    for (Node *current = node;;) {
      Node *root = tree_root(current);
      root->hide_focus_ring = !visible;
      root->focus = current->self;
      if (root == doc) {
        break;
      }
      current = unwrap(root->shadow_host);
    }
    focus_event(r, node, "focus", old);
    if (focus_leaf(doc) == node) {
      focus_event(r, node, "focusin", old);
    }
  }
}

static void focus_node(ZxRuntime *r, Node *node, int focus) {
  focus_with_ring(r, node, focus, 1);
}

static ZxValue request_submit(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static int submit_button(Node *node) {
  if (element_in(node, "input")) {
    return token_in("submit image", input_type(node));
  }
  if (!element_in(node, "button")) {
    return 0;
  }
  return !strcmp(button_type(node), "submit");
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

/* Sends the click EVENT to CLICKED and does what the element is for, unless a listener
 * prevents it. */
static int send_click(ZxRuntime *r, Node *clicked, ZxValue event) {
  Node *node = click_target(clicked);
  if (element_in(node, "input button") && disabled(node)) {
    node = clicked;
  }
  int checkbox = element_in(node, "input") && !strcmp(input_type(node), "checkbox"),
      radio = element_in(node, "input") && !strcmp(input_type(node), "radio");
  ZxValue previous = node->checked;
  unsigned char mixed = node->indeterminate;
  if (checkbox) {
    node->indeterminate = 0;
  }
  Node *rival = NULL;
  int changes = checkbox || (radio && !is_checked(node));
  while (radio && changes && (rival = radio_rival(node, rival)) && !is_checked(rival)) {
  }
  if (changes) {
    set_checked(node, !is_checked(node));
  }
  ZxRoots roots = {r->roots, &previous, 1};
  r->roots = &roots;
  int done = dispatch_event(r, clicked->self, event);
  r->roots = roots.parent;
  if (!done) {
    if (changes) {
      node->checked = previous;
      if (checkbox) {
        node->indeterminate = mixed;
      }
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
      navigate_fragment(r, owner, url, 0);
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
  } else if (element_in(node, "button") && attribute(node, "commandfor") &&
             (!form_owner(node) || !strcmp(button_type(node), "button"))) {
    activate_command(r, node);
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
  return done;
}

/* element.click() */
static ZxValue dispatch_click(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  Node *node = unwrap(args[0]);
  ZxValue event = new_event(r, "PointerEvent", "click"), window = node_window(node);
  const char *const flags[] = {"bubbles", "cancelable", "composed"};
  for (int i = 0; i < 3; i++) {
    set_part(r, event, flags[i], zx_boolean(1));
  }
  set_part(r, event, "isTrusted", zx_boolean(0));
  set_part(r, event, "view", window.type == ZX_USERDATA ? window : zx_null());
  set_part(r, event, "pointerId", zx_number(-1));
  send_click(r, node, event);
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
