/* The document keeps its top layer in presentation order, independently of
 * tree order. Dialog focus and automatic popover dismissal use that order. */
static int inside_overlay(Node *node, Node *owner) {
  for (; node; node = parent_or_host(node)) {
    if (node == owner) {
      return 1;
    }
  }
  return 0;
}

static void remove_overlay(Node *doc, Node *node) {
  ZxValue layer = doc->top_layer;
  if (layer.type == ZX_ARRAY) {
    for (size_t i = layer.heap->length; i; i--) {
      if (unwrap(layer.heap->items[i - 1]) == node) {
        remove_index(layer, i - 1);
        break;
      }
    }
  }
  node->modal = node->popover_open = 0;
  node->previous_focus = zx_void();
}

static void detach_overlays(Node *doc, Node *subtree) {
  if (inside_overlay(zx_userdata_data(doc->fullscreen, &node_class), subtree)) {
    doc->fullscreen = zx_void();
  }
  ZxValue layer = doc->top_layer;
  if (layer.type != ZX_ARRAY) {
    return;
  }
  for (size_t i = layer.heap->length; i; i--) {
    Node *entry = unwrap(layer.heap->items[i - 1]);
    if (inside_overlay(entry, subtree)) {
      remove_overlay(doc, entry);
    }
  }
}

static int outside_modal(Node *node) {
  ZxValue layer = tree_root(node)->top_layer;
  if (layer.type == ZX_ARRAY) {
    for (size_t i = layer.heap->length; i; i--) {
      Node *entry = unwrap(layer.heap->items[i - 1]);
      if (entry->modal) {
        return !inside_overlay(node, entry);
      }
    }
  }
  return 0;
}

static ZxValue overlay_event_task(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  ZxValue event = fn.heap->items[1];
  if (event.type == ZX_VOID) {
    fire_event(r, node, "onclose", 0, 0);
  } else if (node->toggle_event.heap == event.heap) {
    node->toggle_event = zx_void();
    dispatch_event(r, node->self, event);
  }
  return zx_void();
}

static void queue_overlay_event(ZxRuntime *r, Node *node, ZxValue event) {
  ZxValue captures[] = {node->self, event};
  Node *root = tree_root(node);
  ZxValue document =
      root->html.type == HTML_DOCUMENT ? root->self : host_state(r).heap->items[0];
  document_task(r, document, zx_native_closure(r, overlay_event_task, captures, 2),
                zx_array(r, NULL, 0), 0, 0, 0);
}

static int toggle_event(ZxRuntime *r, Node *node, Node *source, int open, int before) {
  ZxValue event = new_event(r, "ToggleEvent", before ? "beforetoggle" : "toggle");
  set_part(r, event, "source", handle(source));
  set_part(r, event, "oldState",
           !before && node->toggle_event.type == ZX_OBJECT
               ? field(r, node->toggle_event, "oldState")
               : zx_utf8(r, open ? "closed" : "open"));
  set_part(r, event, "newState", zx_utf8(r, open ? "open" : "closed"));
  if (before) {
    set_part(r, event, "cancelable", zx_boolean(open));
    return dispatch_event(r, node->self, event);
  }
  node->toggle_event = event;
  queue_overlay_event(r, node, event);
  return 1;
}

static void close_overlay(ZxRuntime *r, Node *node, Node *source, int dialog,
                          ZxValue value) {
  if (node->closing || (dialog ? !attribute(node, "open") : !node->popover_open)) {
    return;
  }
  node->closing = 1;
  toggle_event(r, node, source, 0, 1);
  node->closing = 0;
  Node *doc = tree_root(node);
  Node *focus = zx_userdata_data(doc->focus, &node_class);
  Node *restore = zx_userdata_data(node->previous_focus, &node_class);
  int restore_focus = node->modal || inside_overlay(focus, node);
  remove_overlay(doc, node);
  if (dialog) {
    write_attribute(r, node, "open", zx_void(), 1);
    if (value.type != ZX_VOID) {
      node->return_value = zx_text(r, value);
    }
  }
  toggle_event(r, node, source, 0, 0);
  if (dialog) {
    queue_overlay_event(r, node, zx_void());
  }
  if (restore_focus) {
    if (restore && tree_root(restore) == doc && focusable(restore)) {
      focus_node(r, restore, 1);
    } else if (focus) {
      focus_node(r, focus, 0);
    }
  }
}

static int popover_mode(Node *node) {
  const char *value = attribute(node, "popover");
  if (!value) {
    return 0;
  }
  if (!*value || !strcasecmp(value, "auto")) {
    return 1;
  }
  return !strcasecmp(value, "hint") ? 2 : 3;
}

static void dismiss_popovers(ZxRuntime *r, Node *doc, Node *node, Node *source,
                             int mode) {
  ZxValue layer = doc->top_layer;
  if (layer.type != ZX_ARRAY || mode == 3) {
    return;
  }
  /* Listeners can remove an entry or open a new popover during dismissal. */
  ZxValue pending = zx_array(r, NULL, 0);
  for (size_t i = layer.heap->length; i; i--) {
    Node *entry = unwrap(layer.heap->items[i - 1]);
    if (!entry->popover_open || popover_mode(entry) == 3) {
      continue;
    }
    if (inside_overlay(node, entry) || inside_overlay(source, entry)) {
      break;
    }
    if (mode != 2 || popover_mode(entry) == 2) {
      push(r, pending, entry->self);
    }
  }
  ZxRoots roots = {r->roots, &pending, 1};
  r->roots = &roots;
  for (size_t i = 0; i < pending.heap->length; i++) {
    close_overlay(r, unwrap(pending.heap->items[i]), NULL, 0, zx_void());
  }
  r->roots = roots.parent;
}

static void open_overlay(ZxRuntime *r, Node *node, Node *source, int dialog,
                         int modal) {
  Node *doc = tree_root(node);
  if (dialog && attribute(node, "open")) {
    if (node->modal != modal) {
      dom_exception(r, "InvalidStateError", "dialog already shown in another mode");
    }
    return;
  }
  if (!dialog && node->popover_open) {
    return;
  }
  if (((modal || !dialog) && doc->html.type != HTML_DOCUMENT) || node->modal ||
      node->popover_open) {
    dom_exception(r, "InvalidStateError", "element cannot enter the top layer");
  }
  if (node->opening) {
    return;
  }
  node->opening = 1;
  int allowed = toggle_event(r, node, source, 1, 1);
  if (allowed && tree_root(node) == doc && (dialog || popover_mode(node))) {
    dismiss_popovers(r, doc, node, source, dialog ? 1 : popover_mode(node));
  }
  node->opening = 0;
  if (!allowed) {
    return;
  }
  if (tree_root(node) != doc || node->popover_open ||
      (dialog ? attribute(node, "open") != NULL : !popover_mode(node))) {
    return;
  }
  node->previous_focus = doc->focus;
  if (dialog) {
    write_attribute(r, node, "open", zx_utf8(r, ""), 0);
  }
  if (modal || !dialog) {
    if (doc->top_layer.type == ZX_VOID) {
      doc->top_layer = zx_array(r, NULL, 0);
    }
    push(r, doc->top_layer, node->self);
    node->modal = modal;
    node->popover_open = !dialog;
  }
  toggle_event(r, node, source, 1, 0);
  Node *target = attribute(node, "autofocus") && focusable(node) ? node : NULL;
  for (Node *n = first(node); n && target != node; n = following(node, n)) {
    if (focusable(n)) {
      if (attribute(n, "autofocus")) {
        target = n;
        break;
      }
      if (dialog && !target && tab_reaches(n)) {
        target = n;
      }
    }
  }
  if (target || dialog) {
    focus_node(r, target ? target : node, 1);
  }
}

enum {
  SHOW_DIALOG,
  SHOW_MODAL,
  CLOSE_DIALOG,
  REQUEST_CLOSE,
  SHOW_POPOVER,
  HIDE_POPOVER,
  TOGGLE_POPOVER
};

static ZxValue overlay_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  int op = (int)fn.heap->items[1].number;
  ZxValue arg = count ? args[0] : zx_void();
  if (op <= SHOW_MODAL) {
    open_overlay(r, node, NULL, 1, op == SHOW_MODAL);
  } else if (op <= REQUEST_CLOSE) {
    if (op == CLOSE_DIALOG ||
        (attribute(node, "open") && fire_event(r, node, "oncancel", 0, 1))) {
      close_overlay(r, node, NULL, 1, arg);
    }
  } else {
    if (!popover_mode(node)) {
      dom_exception(r, "NotSupportedError", "missing popover attribute");
    }
    ZxValue force = arg.type == ZX_OBJECT ? field(r, arg, "force") : arg;
    Node *source = arg.type == ZX_OBJECT
                       ? zx_userdata_data(field(r, arg, "source"), &node_class)
                       : NULL;
    int show = op == SHOW_POPOVER ||
               (op == TOGGLE_POPOVER &&
                (force.type == ZX_VOID ? !node->popover_open : zx_truth(force)));
    if (show) {
      open_overlay(r, node, source, 0, 0);
    } else {
      close_overlay(r, node, source, 0, zx_void());
    }
    if (op == TOGGLE_POPOVER) {
      return zx_boolean(node->popover_open);
    }
  }
  return zx_void();
}

static ZxValue read_overlay(ZxRuntime *r, Node *node, const char *name) {
  static const char *const names[] = {"show",         "showModal",   "close",
                                      "requestClose", "showPopover", "hidePopover",
                                      "togglePopover"};
  for (size_t i = element_in(node, "dialog") ? 0 : SHOW_POPOVER;
       i < sizeof names / sizeof *names; i++) {
    if (!strcmp(name, names[i])) {
      ZxValue captures[] = {node->self, zx_number(i)};
      return zx_native_closure(r, overlay_action, captures, 2);
    }
  }
  return zx_void();
}

static void activate_popover(ZxRuntime *r, Node *button) {
  Node *target = target_element(button, "popovertarget");
  if (!target || !popover_mode(target)) {
    return;
  }
  const char *action = attribute(button, "popovertargetaction");
  if (target->popover_open) {
    if (!action || strcasecmp(action, "show")) {
      close_overlay(r, target, button, 0, zx_void());
    }
  } else if (!action || strcasecmp(action, "hide")) {
    open_overlay(r, target, button, 0, 0);
  }
}

static void activate_command(ZxRuntime *r, Node *button) {
  Node *target = target_element(button, "commandfor");
  if (!target) {
    return;
  }
  ZxValue command = read_control(r, button, "command");
  char name[64];
  member_name(command, name);
  int custom = command.heap->length >= 2 && command.heap->text[0] == '-' &&
               command.heap->text[1] == '-';
  int popover = token_in("show-popover hide-popover toggle-popover", name);
  if (!custom &&
      (!*name || (popover ? !popover_mode(target) : !element_in(target, "dialog")))) {
    return;
  }
  ZxValue event = new_event(r, "CommandEvent", "command");
  set_part(r, event, "source", button->self);
  set_part(r, event, "command", command);
  set_part(r, event, "cancelable", zx_boolean(1));
  if (!dispatch_event(r, target->self, event) || custom ||
      tree_root(target)->html.type != HTML_DOCUMENT) {
    return;
  }
  if (popover && popover_mode(target)) {
    if (target->popover_open && strcmp(name, "show-popover")) {
      close_overlay(r, target, button, 0, zx_void());
    } else if (!target->popover_open && strcmp(name, "hide-popover") &&
               !target->modal) {
      open_overlay(r, target, button, 0, 0);
    }
  } else if (!popover && !strcmp(name, "show-modal")) {
    if (!attribute(target, "open") && !target->popover_open) {
      open_overlay(r, target, button, 1, 1);
    }
  } else if (!popover && attribute(target, "open") &&
             (!strcmp(name, "close") || fire_event(r, target, "oncancel", 0, 1))) {
    const char *value = attribute(button, "value");
    close_overlay(r, target, button, 1, zx_utf8(r, value ? value : ""));
  }
}
