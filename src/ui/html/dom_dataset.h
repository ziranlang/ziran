/* The `data-` attributes of an element as an object: `node.dataset.userId` is the
 * attribute data-user-id. */

/* The attribute behind KEY, which the caller frees, or NULL for a key that cannot have
 * one. */
static char *dataset_attribute(const char *key) {
  size_t size = strlen(key);
  char *name = size > (SIZE_MAX - 6) / 2 ? NULL : malloc(6 + size * 2);
  if (!name) {
    zx_error("dataset key too large");
  }
  memcpy(name, "data-", 5);
  size_t out = 5;
  for (size_t i = 0; i < size; i++) {
    unsigned char c = (unsigned char)key[i];
    if (c == '-' && key[i + 1] >= 'a' && key[i + 1] <= 'z') {
      free(name);
      return NULL;
    }
    if (c >= 'A' && c <= 'Z') {
      name[out++] = '-';
    }
    name[out++] = (char)html_ascii_lower(c);
  }
  name[out] = 0;
  return name;
}

static ZxValue dataset_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  if (zx_is_symbol(args[1])) {
    return zx_void();
  }
  char *key = zx_to_utf8(r, zx_text(r, args[1])), *name = dataset_attribute(key);
  if (count == 3 && (!name || strpbrk(name, " \t\r\n\f/=>\"'"))) {
    char why[512];
    snprintf(why, sizeof why,
             "Failed to set a named property '%.140s' on 'DOMStringMap': '%s%.140s' is "
             "not a valid %s name.",
             key, name ? "data-" : "", key, name ? "attribute" : "property");
    free(name);
    free(key);
    dom_exception(r, name ? "InvalidCharacterError" : "SyntaxError", why);
  }
  free(key);
  ZxValue result = zx_void();
  if (count == 3) {
    write_attribute(r, node, name, zx_text(r, args[2]), 0);
  } else if (name) {
    const char *value = attribute(node, name);
    result = value ? zx_utf8(r, value) : result;
  }
  free(name);
  return result;
}

static ZxValue dataset(ZxRuntime *r, Node *node) {
  if (node->dataset.type == ZX_VOID) {
    node->dataset = zx_userdata(r, &list_classes[STRING_MAP], NULL,
                                zx_native_closure(r, dataset_access, &node->self, 1));
  }
  return node->dataset;
}

static ZxValue dataset_keys(ZxRuntime *r, Node *node) {
  ZxValue keys = zx_array(r, NULL, 0);
  for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
    if (strncmp(a->name, "data-", 5) ||
        strpbrk(a->name, "ABCDEFGHIJKLMNOPQRSTUVWXYZ")) {
      continue;
    }
    char *key = strdup(a->name + 5), *to = key;
    if (!key) {
      zx_error("out of memory");
    }
    for (const char *from = key; *from; from++) {
      int joins = *from == '-' && from[1] >= 'a' && from[1] <= 'z';
      from += joins;
      *to++ = (char)(joins ? *from - 32 : *from);
    }
    push(r, keys, zx_utf8_bytes(r, key, (size_t)(to - key)));
    free(key);
  }
  return keys;
}

/* What `Object.keys(node.dataset)` and `delete node.dataset.key` do. */
static int dataset_operation(ZxRuntime *r, int operation, const ZxValue *args,
                             size_t count, ZxValue *result) {
  Node *node = unwrap(list_state(args[0])[0]);
  if (operation == ZX_OPERATION_OWN_KEYS) {
    *result = dataset_keys(r, node);
    return 1;
  }
  if (count < 2 || zx_is_symbol(args[1])) {
    return 0;
  }
  if (operation == ZX_OPERATION_DELETE) {
    char *key = zx_to_utf8(r, zx_text(r, args[1])), *name = dataset_attribute(key);
    free(key);
    if (name && attribute(node, name)) {
      write_attribute(r, node, name, zx_void(), 1);
    }
    free(name);
    *result = zx_boolean(1);
    return 1;
  }
  ZxValue pair[] = {args[0], args[1]};
  ZxValue value = operation == ZX_OPERATION_OWN_PROPERTY
                      ? dataset_access(r, args[0].heap->items[0], pair, 2)
                      : zx_void();
  if (value.type == ZX_VOID) {
    return 0;
  }
  *result = property_of(r, value, 1, 1);
  return 1;
}
