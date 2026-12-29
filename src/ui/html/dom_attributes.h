/* Parsed nodes initially borrow their attributes from the original document.
 * A write replaces just this element's attribute arena, including normalized
 * URL and autocomplete strings. Existing node references never change. */
static HtmlAttribute *copy_attribute(HtmlParser *parser, const char *key,
                                     const char *value, int fold) {
  HtmlAttribute *item = html_allocate(parser, sizeof *item);
  char *name = html_copy(parser, key, strlen(key));
  for (char *c = name; fold && *c; c++) {
    *c = (char)html_ascii_lower((unsigned char)*c);
  }
  *item =
      (HtmlAttribute){.name = name, .value = html_copy(parser, value, strlen(value))};
  return item;
}

/* FOLD says that NAME can be in any case. Names that are there already stay. */
static int update_attribute(Node *node, const char *name, const char *value, int fold) {
  HtmlDocument *store = calloc(1, sizeof *store);
  if (!store) {
    return 0;
  }
  HtmlParser parser = {.document = store};
  if (setjmp(parser.allocation_failure)) {
    html_document_free(store);
    return 0;
  }
  HtmlAttribute *head = NULL, *last = NULL;
  int found = 0;
  for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
    int match = fold ? html_ascii_equal(name, a->name) : !strcmp(name, a->name);
    found |= match;
    if (match && !value) {
      continue;
    }
    HtmlAttribute *item = copy_attribute(&parser, a->name, match ? value : a->value, 0);
    if (last) {
      last->next = item;
    } else {
      head = item;
    }
    last = item;
  }
  if (!found && value) {
    HtmlAttribute *item = copy_attribute(&parser, name, value, fold);
    if (last) {
      last->next = item;
    } else {
      head = item;
    }
  }
  if (folds_names(node)) {
    html_prepare_attributes(&parser, node->html.name, head);
  }
  html_document_free(node->attr_store);
  node->attr_store = store;
  node->html.attributes = head;
  return 1;
}

/* The name as the attributes of NODE have it. */
static ZxValue attribute_key(ZxRuntime *r, Node *node, const char *name) {
  ZxValue key = zx_utf8(r, name);
  return folds_names(node) ? zx_text_case(r, key, 0) : key;
}

static void media_select(ZxRuntime *, Node *);
static void request_track(ZxRuntime *, Node *, int);
static void write_attribute(ZxRuntime *, Node *, const char *, ZxValue, int);
static void svg_lists_changed(ZxRuntime *, Node *, const char *);
static void attr_removed(ZxRuntime *, Node *, const char *, ZxValue);
static int attributes_operation(ZxRuntime *, int, const ZxValue *, size_t, ZxValue *);
static int toggle_event(ZxRuntime *, Node *, Node *, int, int);

/* The next open details element from OTHER on that has the name of NODE. */
static Node *details_rival(Node *root, Node *node, Node *other) {
  const char *name = attribute(node, "name");
  for (; name && *name && other; other = following(root, other)) {
    if (other != node && element_in(other, "details") && attribute(other, "open") &&
        attribute(other, "name") && !strcmp(attribute(other, "name"), name)) {
      return other;
    }
  }
  return NULL;
}

/* A details element opened or closed. Of those with one name, only one is open. */
static void details_toggled(ZxRuntime *r, Node *node, int open) {
  toggle_event(r, node, NULL, open, 0);
  Node *root = tree_root(node), *other = root;
  while (open && (other = details_rival(root, node, other))) {
    write_attribute(r, other, "open", zx_void(), 1);
  }
}

/* Markup can have open details elements too. The first of a name stays open. */
static void details_parsed(ZxRuntime *r, Node *root) {
  for (Node *node = root; node; node = following(root, node)) {
    if (!element_in(node, "details") || !attribute(node, "open")) {
      continue;
    }
    toggle_event(r, node, NULL, 1, 0);
    Node *other = node;
    while ((other = details_rival(root, node, other))) {
      toggle_event(r, other, NULL, 1, 0);
      write_attribute(r, other, "open", zx_void(), 1);
    }
  }
}

static ZxValue stored_namespace(ZxRuntime *, Node *, const char *);

static void write_attribute(ZxRuntime *r, Node *node, const char *key, ZxValue input,
                            int remove) {
  int toggled = element_in(node, "details") && !strcasecmp(key, "open") &&
                (attribute(node, key) != NULL) == remove;
  ZxValue space =
      node->attributes.type == ZX_ARRAY ? stored_namespace(r, node, key) : zx_null();
  const char *old = attribute(node, key);
  ZxValue previous = old ? zx_utf8(r, old) : zx_null();
  char *text = remove ? NULL : zx_to_utf8(r, input);
  int ok = update_attribute(node, key, text, folds_names(node));
  free(text);
  if (ok && !remove && !strcasecmp(key, "async") && element_in(node, "script")) {
    node->force_async = 0;
  }
  if (ok && ((remove && !strcasecmp(key, "open") && node->modal) ||
             (!strcasecmp(key, "popover") && node->popover_open))) {
    remove_overlay(tree_root(node), node);
  }
  if (ok && node->definition.type == ZX_FUNCTION &&
      (!remove || previous.type != ZX_NULL)) {
    custom_attribute(r, node, key, previous);
  }
  if (ok && element_in(node, "fieldset") && !strcasecmp(key, "disabled")) {
    custom_tree(r, node, 0);
  }
  if (ok) {
    if (node->html.ns == HTML_NS_SVG) {
      svg_lists_changed(r, node, key);
    }
    select_attribute_changed(node, key);
    image_attribute_changed(r, node, key);
    if (!remove && element_in(node, "audio video") && !strcasecmp(key, "src")) {
      media_select(r, node);
    }
    if (element_in(node, "track") && !strcasecmp(key, "src")) {
      request_track(r, node, 1);
    }
    handler_attribute(r, node, key);
    if (remove && previous.type != ZX_NULL) {
      attr_removed(r, node, key, previous);
    }
    if (!remove || previous.type != ZX_NULL) {
      mutation_attribute(r, node, key, previous, space);
    }
  }
  if (ok && toggled) {
    details_toggled(r, node, !remove);
  }
  if (ok && element_in(node, "canvas") &&
      (!strcasecmp(key, "width") || !strcasecmp(key, "height"))) {
    canvas_attribute_changed(r, node);
  }
  if (!ok) {
    zx_error("cannot allocate DOM attributes");
  }
}
