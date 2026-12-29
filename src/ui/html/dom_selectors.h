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

static int svg_tag(Node *node, const char *names) {
  return node && node->html.type == HTML_ELEMENT && node->html.ns == HTML_NS_SVG &&
         token_in(names, node->html.name);
}

static int style_element(Node *node) {
  return element_in(node, "style") || svg_tag(node, "style");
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
static ZxValue validity(ZxRuntime *, Node *, int);
static int will_validate(Node *);
static ZxValue control_value(ZxRuntime *, Node *);
static const char *direction_of(ZxRuntime *, Node *);
static ZxValue document_url(ZxRuntime *, Node *);
static ZxValue url_part(ZxRuntime *, ZxValue, const char *);
static ZxValue field(ZxRuntime *, ZxValue, const char *);
static int submit_button(Node *);
static size_t decode_percent(char *);

/* Whether NODE has one of the states that a program gives a custom element. */
static int custom_state(const Node *node, const char *name) {
  if (node->states.type != ZX_ARRAY) {
    return 0;
  }
  size_t n = strlen(name);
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
  return 0;
}

static Node *radio_rival(Node *, Node *);

/* Whether no radio button of the group of NODE is checked. */
static int group_unchecked(Node *node) {
  int checked = is_checked(node);
  for (Node *n = NULL; !checked && (n = radio_rival(node, n));) {
    checked = is_checked(n);
  }
  return !checked;
}

static int element_valid(ZxRuntime *r, Node *node) {
  if (!element_in(node, "form fieldset")) {
    return zx_truth(validity(r, node, 0));
  }
  for (Node *n = first(node); n; n = following(node, n)) {
    if ((element_in(n, "input select textarea button") || n->form_associated) &&
        will_validate(n) && !zx_truth(validity(r, n, 0))) {
      return 0;
    }
  }
  return 1;
}

static int default_state(Node *node) {
  if (element_in(node, "option")) {
    return attribute(node, "selected") != NULL;
  }
  if (element_in(node, "input") && token_in("checkbox radio", input_type(node))) {
    return attribute(node, "checked") != NULL;
  }
  Node *form = node;
  while (form && !element_in(form, "form")) {
    form = parent(form);
  }
  for (Node *n = form; submit_button(node) && n; n = following(form, n)) {
    if (submit_button(n)) {
      return n == node;
    }
  }
  return 0;
}

static int target_state(ZxRuntime *r, Node *node) {
  const char *id = attribute(node, "id");
  Node *root = tree_root(node);
  if (!id || !*id || root->html.type != HTML_DOCUMENT) {
    return 0;
  }
  char *hash = zx_to_utf8(r, url_part(r, document_url(r, root), "hash"));
  char *name = hash + (*hash == '#');
  decode_percent(name);
  int target = !strcmp(name, id);
  free(hash);
  return target;
}

static int language_state(Node *node, const char *ranges) {
  for (; node; node = parent(node)) {
    const char *language = attribute(node, "lang");
    language = language ? language : attribute(node, "xml:lang");
    if (language) {
      CssAttribute lang = {"lang", language};
      CssNode element = {.attributes = &lang, .attribute_count = 1};
      return css_tree_pseudo_match(&element, "lang", 4, ranges);
    }
  }
  return 0;
}

static int empty_state(Node *node) {
  for (Node *child = first(node); child; child = next(child)) {
    if (child->html.type == HTML_ELEMENT ||
        (child->html.type == HTML_TEXT && child->html.data_length)) {
      return 0;
    }
  }
  return 1;
}

/* Whether no sibling before NODE, or with BACK after it, is an element, or with TYPE
 * one of the same name. */
static int outermost(Node *node, int back, int type) {
  for (Node *n = back ? next(node) : node->previous; n;
       n = back ? next(n) : n->previous) {
    if (n->html.type == HTML_ELEMENT &&
        (!type || !strcmp(n->html.name, node->html.name))) {
      return 0;
    }
  }
  return 1;
}

/* Whether an element has the state `:NAME` or `:NAME(ARGUMENT)` of a selector. There is
 * no pointer here, so `hover` and the like match nothing. */
static int state_matches(ZxRuntime *r, Node *node, const char *name,
                         const char *argument) {
  if (!strcmp(name, "root")) {
    return parent(node) && parent(node)->html.type == HTML_DOCUMENT;
  }
  if (!strcmp(name, "empty")) {
    return empty_state(node);
  }
  if (token_in("first-child last-child only-child first-of-type last-of-type "
               "only-of-type",
               name)) {
    int type = strstr(name, "type") != NULL;
    return (*name == 'l' || outermost(node, 0, type)) &&
           (*name == 'f' || outermost(node, 1, type));
  }
  if (!strcmp(name, "lang")) {
    return language_state(node, argument);
  }
  if (!strcmp(name, "dir")) {
    return !strcasecmp(argument, direction_of(r, node));
  }
  if (!strcmp(name, "state")) {
    return custom_state(node, argument);
  }
  if (!strcmp(name, "fullscreen")) {
    return zx_userdata_data(tree_root(node)->fullscreen, &node_class) == node;
  }
  if (!strcmp(name, "modal")) {
    return node->modal;
  }
  if (!strcmp(name, "popover-open")) {
    return node->popover_open;
  }
  if (!strcmp(name, "open")) {
    return element_in(node, "details dialog") && attribute(node, "open");
  }
  if (token_in("link any-link", name)) {
    return element_in(node, "a area") && attribute(node, "href");
  }
  if (!strcmp(name, "target")) {
    return target_state(r, node);
  }
  if (!strcmp(name, "defined")) {
    return node->definition.type == ZX_FUNCTION || !strchr(node->html.name, '-');
  }
  if (token_in("focus focus-visible focus-within", name)) {
    Node *active = zx_userdata_data(tree_root(node)->focus, &node_class);
    while (!strcmp(name, "focus-within") && active && active != node) {
      active = parent(active);
    }
    return active == node &&
           (strcmp(name, "focus-visible") || !tree_root(node)->hide_focus_ring);
  }
  if (!strcmp(name, "checked")) {
    return element_in(node, "option")
               ? option_state(node)
               : element_in(node, "input") &&
                     token_in("checkbox radio", input_type(node)) && is_checked(node);
  }
  if (!strcmp(name, "indeterminate")) {
    if (element_in(node, "input") && !strcmp(input_type(node), "checkbox")) {
      return node->indeterminate;
    }
    return element_in(node, "progress")
               ? !attribute(node, "value")
               : element_in(node, "input") && !strcmp(input_type(node), "radio") &&
                     group_unchecked(node);
  }
  if (!strcmp(name, "default")) {
    return default_state(node);
  }
  if (token_in("enabled disabled", name)) {
    return (node->form_associated ||
            element_in(node,
                       "button fieldset input optgroup option select textarea")) &&
           disabled(node) == (*name == 'd');
  }
  if (token_in("required optional", name)) {
    return element_in(node, "input select textarea") &&
           (attribute(node, "required") != NULL) == (*name == 'r');
  }
  if (token_in("read-only read-write", name)) {
    int writable = accepts_readonly(node)
                       ? !disabled(node) && !attribute(node, "readonly")
                       : editable(node);
    return writable == !strcmp(name, "read-write");
  }
  if (!strcmp(name, "placeholder-shown")) {
    return element_in(node, "input textarea") && attribute(node, "placeholder") &&
           !control_value(r, node).heap->length;
  }
  if (token_in("valid invalid", name)) {
    return (element_in(node, "form fieldset") ||
            ((element_in(node, "input select textarea button") ||
              node->form_associated) &&
             will_validate(node))) &&
           element_valid(r, node) == (*name == 'v');
  }
  if (token_in("in-range out-of-range", name)) {
    if (!element_in(node, "input") || !will_validate(node) ||
        !(attribute(node, "min") || attribute(node, "max"))) {
      return 0;
    }
    ZxValue state = validity(r, node, 1);
    int out = zx_truth(field(r, state, "rangeUnderflow")) ||
              zx_truth(field(r, state, "rangeOverflow"));
    return out == (*name == 'o');
  }
  return 0;
}
