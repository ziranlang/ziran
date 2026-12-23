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

static int update_attribute(Node *node, const char *name, const char *value) {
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
  int found = 0, fold = !node->xml && node->html.ns == HTML_NS_HTML;
  for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
    int match = fold ? html_ascii_equal(name, a->name) : !strcmp(name, a->name);
    found |= match;
    if (match && !value) {
      continue;
    }
    HtmlAttribute *item =
        copy_attribute(&parser, a->name, match ? value : a->value, fold);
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
  if (fold) {
    html_prepare_attributes(&parser, node->html.name, head);
  }
  html_document_free(node->attr_store);
  node->attr_store = store;
  node->html.attributes = head;
  return 1;
}

static void write_attribute(ZxRuntime *, Node *, const char *, ZxValue, int);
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

static void write_attribute(ZxRuntime *r, Node *node, const char *key, ZxValue input,
                            int remove) {
  int toggled = element_in(node, "details") && !strcasecmp(key, "open") &&
                (attribute(node, key) != NULL) == remove;
  const char *old = node->definition.type == ZX_FUNCTION ? attribute(node, key) : NULL;
  ZxValue previous = old ? zx_utf8(r, old) : zx_null();
  char *text = remove ? NULL : zx_to_utf8(r, input);
  int ok = update_attribute(node, key, text);
  free(text);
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
    select_attribute_changed(node, key);
    image_attribute_changed(r, node, key);
    mutation_attribute(r, node, key);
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
