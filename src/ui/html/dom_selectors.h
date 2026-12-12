/* Small, display-independent subset of Selectors used by the DOM host. */
static const char *attribute(Node *node, const char *name) {
  if (!node->xml && node->html.ns == HTML_NS_HTML) {
    return html_element_attribute(&node->html, name);
  }
  for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
    if (!strcmp(name, a->name)) {
      return a->value;
    }
  }
  return NULL;
}

static int element_in(Node *node, const char *names) {
  return node && node->html.type == HTML_ELEMENT && node->html.ns == HTML_NS_HTML &&
         token_in(names, node->html.name);
}

static const char *input_type(Node *node) {
  static const char *const types[] = {
      "hidden",   "text",  "search", "tel",      "url",   "email",
      "password", "date",  "month",  "week",     "time",  "datetime-local",
      "number",   "range", "color",  "checkbox", "radio", "file",
      "submit",   "image", "reset",  "button"};
  const char *type = attribute(node, "type");
  for (size_t i = 0; type && i < sizeof types / sizeof *types; i++) {
    if (!strcasecmp(type, types[i])) {
      return types[i];
    }
  }
  return "text";
}

static int disabled(Node *node) {
  if (attribute(node, "disabled")) {
    return 1;
  }
  if (element_in(node, "option optgroup")) {
    return element_in(node, "option") && element_in(parent(node), "optgroup") &&
           attribute(parent(node), "disabled");
  }
  for (Node *p = parent(node); p; node = p, p = parent(p)) {
    if (element_in(p, "fieldset") && attribute(p, "disabled")) {
      /* The subtree of the first legend is exempt from this fieldset. */
      Node *legend = first(p);
      while (legend && !element_in(legend, "legend")) {
        legend = next(legend);
      }
      if (node != legend) {
        return 1;
      }
    }
  }
  return 0;
}

static int editable(Node *node) {
  for (; node; node = parent(node)) {
    if (node->html.type == HTML_DOCUMENT && node->design_mode) {
      return 1;
    }
    const char *value = attribute(node, "contenteditable");
    if (value && (!*value || !strcasecmp(value, "true") ||
                  !strcasecmp(value, "plaintext-only"))) {
      return 1;
    }
    if (value && !strcasecmp(value, "false")) {
      return 0;
    }
  }
  return 0;
}

static int accepts_readonly(Node *node) {
  return element_in(node, "textarea") ||
         (element_in(node, "input") &&
          token_in("text search url tel email password date month week time "
                   "datetime-local number",
                   input_type(node)));
}

static Node *tree_root(Node *node) {
  while (parent(node)) {
    node = parent(node);
  }
  return node;
}

static int is_checked(Node *node) {
  return node->checked.type == ZX_BOOLEAN ? zx_truth(node->checked)
                                          : attribute(node, "checked") != NULL;
}

static int option_state(Node *);

static int pseudo_matches(Node *node, const char *selector) {
  if (!strcmp(selector, ":fullscreen")) {
    return zx_userdata_data(tree_root(node)->fullscreen, &node_class) == node;
  }
  if (!strcmp(selector, ":modal")) {
    return node->modal;
  }
  if (!strcmp(selector, ":popover-open")) {
    return node->popover_open;
  }
  if (!strcmp(selector, ":checked") && element_in(node, "option")) {
    return option_state(node);
  }
  if (!strcmp(selector, ":defined")) {
    return node->definition.type == ZX_FUNCTION || !strchr(node->html.name, '-');
  }
  if (!strncmp(selector, ":state(", 7)) {
    const char *name = selector + 7;
    size_t n = strcspn(name, ")");
    if (!n || strcmp(name + n, ")")) {
      zx_error("invalid state selector");
    }
    if (node->states.type == ZX_ARRAY) {
      for (size_t i = 0; i < node->states.heap->length; i++) {
        ZxValue state = node->states.heap->items[i];
        size_t j = 0;
        while (j < n && j < state.heap->length &&
               state.heap->text[j] == (unsigned char)name[j]) {
          j++;
        }
        if (j == n && j == state.heap->length) {
          return 1;
        }
      }
    }
    return 0;
  }
  if (!strcmp(selector, ":focus") || !strcmp(selector, ":focus-within")) {
    Node *active = zx_userdata_data(tree_root(node)->focus, &node_class);
    if (!strcmp(selector, ":focus-within")) {
      while (active && active != node) {
        active = parent(active);
      }
    }
    return active == node;
  }
  if (!strcmp(selector, ":checked")) {
    return element_in(node, "input") && token_in("checkbox radio", input_type(node)) &&
           is_checked(node);
  }
  if (!strcmp(selector, ":enabled") || !strcmp(selector, ":disabled")) {
    return (node->form_associated ||
            element_in(node,
                       "button fieldset input optgroup option select textarea")) &&
           disabled(node) == !strcmp(selector, ":disabled");
  }
  if (!strcmp(selector, ":read-only") || !strcmp(selector, ":read-write")) {
    int writable = accepts_readonly(node)
                       ? !disabled(node) && !attribute(node, "readonly")
                       : editable(node);
    return writable == !strcmp(selector, ":read-write");
  }
  zx_error("unsupported DOM pseudo-class %s", selector);
}

static int attribute_matches(Node *node, const char *p) {
  const char *space = " \t\r\n\f";
  p += strspn(p, space);
  size_t size = strcspn(p, " \t\r\n\f=~]");
  const char *value = NULL;
  if (!size) {
    zx_error("missing selector attribute");
  }
  for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
    if (strlen(a->name) == size && !strncasecmp(a->name, p, size)) {
      value = a->value;
      break;
    }
  }
  int fold =
      size == 4 && !strncasecmp(p, "type", 4) && element_in(node, "input button");
  p += size;
  p += strspn(p, space);
  if (!strcmp(p, "]")) {
    return value != NULL;
  }
  int tokens = *p == '~';
  p += tokens;
  if (*p != '=') {
    zx_error("unsupported DOM attribute operator");
  }
  p++;
  p += strspn(p, space);
  char quote = *p == '\'' || *p == '"' ? *p++ : 0;
  const char *end = quote ? strchr(p, quote) : p + strcspn(p, " \t\r\n\f]");
  if (!end || (!quote && p == end)) {
    zx_error("invalid attribute selector value");
  }
  const char *tail = end + !!quote;
  tail += strspn(tail, space);
  if ((*tail == 's' || *tail == 'i') && tail != end + !!quote) {
    fold = *tail++ == 'i';
    tail += strspn(tail, space);
  }
  if (strcmp(tail, "]")) {
    zx_error("unsupported attribute selector suffix");
  }
  size = (size_t)(end - p);
  if (!value) {
    return 0;
  }
  do {
    if (tokens) {
      value += strspn(value, space);
    }
    size_t n = tokens ? strcspn(value, space) : strlen(value);
    if (n == size && (n || !tokens) &&
        !(fold ? strncasecmp(value, p, n) : memcmp(value, p, n))) {
      return 1;
    }
    value += n;
  } while (tokens && *value);
  return 0;
}
