/* Sanitize parsed nodes in a detached fragment. Input is never reparsed after
 * filtering, and no node is connected until the entire fragment is ready. */
static ZxValue sanitizer_config(ZxRuntime *r, ZxValue config) {
  if (config.type == ZX_VOID) {
    return zx_object(r, NULL, NULL, 0);
  }
  if (config.type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "invalid sanitizer configuration");
  }
  ZxValue normalized = zx_object(r, NULL, NULL, 0);
  const char *lists[] = {"elements", "removeElements", "attributes",
                         "removeAttributes"};
  for (size_t i = 0; i < 4; i++) {
    ZxValue list = field(r, config, lists[i]);
    if (list.type == ZX_VOID) {
      continue;
    }
    if (list.type != ZX_ARRAY ||
        (i % 2 && field(r, config, lists[i - 1]).type != ZX_VOID)) {
      dom_exception(r, "TypeError", "conflicting or invalid sanitizer lists");
    }
    ZxValue result = zx_array(r, NULL, 0);
    for (size_t j = 0; j < list.heap->length; j++) {
      ZxValue item = list.heap->items[j];
      ZxValue name =
          item.type == ZX_STRING ? item : init_field(r, item, "name", zx_void());
      if (name.type != ZX_STRING) {
        dom_exception(r, "TypeError", "expected sanitizer name");
      }
      ZxValue entry = zx_object(r, NULL, NULL, 0);
      put(r, entry, "name", name);
      put(r, entry, "namespace",
          init_field(r, item, "namespace",
                     i < 2 ? zx_utf8(r, "http://www.w3.org/1999/xhtml") : zx_null()));
      push(r, result, entry);
    }
    put(r, normalized, lists[i], result);
  }
  put(r, normalized, "comments", init_field(r, config, "comments", zx_boolean(0)));
  return normalized;
}

static ZxValue get_sanitizer_config(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)args;
  (void)count;
  return clone_value(r, fn.heap->items[0]);
}

static const ZxClass sanitizer_class = {"Sanitizer", NULL, NULL};

static ZxValue sanitizer(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  ZxValue config = sanitizer_config(r, count ? args[0] : zx_void());
  ZxValue methods = zx_object(r, NULL, NULL, 0);
  put(r, methods, "get", zx_native_closure(r, get_sanitizer_config, &config, 1));
  return zx_userdata(r, &sanitizer_class, NULL, methods);
}

static int sanitizer_listed(ZxRuntime *r, ZxValue list, const char *name, int element) {
  if (list.type != ZX_ARRAY) {
    return 0;
  }
  ZxValue key = zx_utf8(r, name), html = zx_utf8(r, "http://www.w3.org/1999/xhtml");
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue item = list.heap->items[i];
    ZxValue ns = field(r, item, "namespace");
    if (element ? !zx_truth(zx_binary(r, 6, ns, html)) : ns.type != ZX_NULL) {
      continue;
    }
    if (zx_truth(zx_binary(r, 6, field(r, item, "name"), key))) {
      return 1;
    }
  }
  return 0;
}

static int sanitizer_allowed(ZxRuntime *r, ZxValue config, const char *name,
                             int element) {
  ZxValue keep = field(r, config, element ? "elements" : "attributes");
  if (keep.type == ZX_ARRAY) {
    return sanitizer_listed(r, keep, name, element);
  }
  return !sanitizer_listed(
      r, field(r, config, element ? "removeElements" : "removeAttributes"), name,
      element);
}

static int script_url(const char *value) {
  while (*value && (unsigned char)*value <= 32) {
    value++;
  }
  const char *scheme = "javascript:";
  for (; *scheme; scheme++) {
    while (*value == '\n' || *value == '\t' || *value == '\r') {
      value++;
    }
    if (html_ascii_lower(*value++) != *scheme) {
      return 0;
    }
  }
  return 1;
}

static void sanitize_children(ZxRuntime *r, Node *fragment, ZxValue config) {
  for (Node *node = first(fragment), *after; node; node = after) {
    after = next(node);
    if (node->html.type == HTML_TEXT) {
      continue;
    }
    if (node->html.type == HTML_COMMENT && zx_truth(field(r, config, "comments"))) {
      continue;
    }
    if (node->html.type != HTML_ELEMENT || node->html.ns != HTML_NS_HTML ||
        element_in(node, "script iframe frame frameset object embed base link meta "
                         "style noscript noembed noframes xmp plaintext") ||
        !sanitizer_allowed(r, config, node->html.name, 1)) {
      detach(r, node);
      continue;
    }
    /* Iterate the immutable parser list while removals update the live copy. */
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      const char *key = a->name;
      if (!strncasecmp(key, "on", 2) || token_in("srcdoc style is", key) ||
          !sanitizer_allowed(r, config, key, 0) ||
          (token_in("href src action formaction xlink:href", key) &&
           script_url(a->value))) {
        write_attribute(r, node, key, zx_void(), 1);
      }
    }
    sanitize_children(r, node->html.template_content ? unwrap(node->content) : node,
                      config);
  }
}

static void set_html(ZxRuntime *r, Node *node, const ZxValue *args, size_t count,
                     int safe) {
  if (!count) {
    dom_exception(r, "TypeError", "markup required");
  }
  ZxValue option = count > 1 && args[1].type == ZX_OBJECT
                       ? field(r, args[1], "sanitizer")
                       : zx_void();
  if (!safe && option.type == ZX_VOID) {
    replace_content(r, node, args[0], 1);
    return;
  }
  ZxValue config =
      option.type == ZX_USERDATA && option.heap->userdata_class == &sanitizer_class
          ? zx_call(r, field(r, option, "get"), NULL, 0)
          : sanitizer_config(r, option);
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, args[0], &length);
  HtmlDocument *parsed = html_fragment_parse(&node->html, bytes, length);
  free(bytes);
  Node *fragment = import_tree(r, parsed);
  sanitize_children(r, fragment, config);
  if (node->html.template_content) {
    node = unwrap(node->content);
  }
  while (first(node)) {
    detach(r, first(node));
  }
  append(r, node, fragment);
}
