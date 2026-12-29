/* Normalize the configuration once. The public get() result is a deep copy,
 * so later input mutations cannot change the filter or its list invariants. */
static const char html_sanitizer_namespace[] = "http://www.w3.org/1999/xhtml";
static const char *attribute_namespace(Node *, const char *, const char **);

static size_t sanitizer_find(ZxRuntime *r, ZxValue list, ZxValue name, ZxValue ns) {
  if (list.type == ZX_ARRAY) {
    for (size_t i = 0; i < list.heap->length; i++) {
      ZxValue entry = list.heap->items[i];
      if (zx_same_value(field(r, entry, "name"), name) &&
          zx_same_value(field(r, entry, "namespace"), ns)) {
        return i;
      }
    }
  }
  return SIZE_MAX;
}

static int sanitizer_contains(ZxRuntime *r, ZxValue list, ZxValue item) {
  return sanitizer_find(r, list, field(r, item, "name"), field(r, item, "namespace")) !=
         SIZE_MAX;
}

static void sanitizer_attributes(ZxRuntime *, ZxValue, ZxValue, int);

static ZxValue sanitizer_name(ZxRuntime *r, ZxValue item, int element, int options) {
  ZxValue name = item.type == ZX_STRING ? item : init_field(r, item, "name", zx_void());
  if (name.type != ZX_STRING) {
    dom_exception(r, "TypeError", "Expected a sanitizer name");
  }
  ZxValue entry = zx_object(r, NULL, NULL, 0);
  ZxRoots keep = {r->roots, &entry, 1};
  r->roots = &keep;
  put(r, entry, "name", name);
  ZxValue ns = init_field(r, item, "namespace", zx_void());
  if (ns.type == ZX_VOID) {
    ns = element ? zx_utf8(r, html_sanitizer_namespace) : zx_null();
  }
  put(r, entry, "namespace", ns.type == ZX_NULL ? ns : zx_text(r, ns));
  if (options) {
    sanitizer_attributes(r, entry, item, 0);
  }
  r->roots = keep.parent;
  return entry;
}

static ZxValue sanitizer_list(ZxRuntime *r, ZxValue input, int element, int options) {
  if (input.type != ZX_VOID && input.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Expected a sanitizer list");
  }
  ZxValue result = zx_array(r, NULL, 0);
  ZxRoots keep = {r->roots, &result, 1};
  r->roots = &keep;
  for (size_t i = 0; input.type == ZX_ARRAY && i < input.heap->length; i++) {
    ZxValue item = sanitizer_name(r, input.heap->items[i], element, options);
    if (sanitizer_contains(r, result, item)) {
      dom_exception(r, "TypeError", "Duplicate sanitizer entry");
    }
    push(r, result, item);
  }
  r->roots = keep.parent;
  return result;
}

static void sanitizer_attributes(ZxRuntime *r, ZxValue output, ZxValue input,
                                 int global) {
  ZxValue allow = init_field(r, input, "attributes", zx_void()),
          remove = init_field(r, input, "removeAttributes", zx_void());
  if (allow.type != ZX_VOID && remove.type != ZX_VOID) {
    dom_exception(r, "TypeError", "Conflicting attribute lists");
  }
  if (allow.type != ZX_VOID) {
    put(r, output, "attributes", sanitizer_list(r, allow, 0, 0));
  }
  if (global) {
    put(r, output, "comments", init_field(r, input, "comments", zx_boolean(1)));
    put(r, output, "javascriptURLs",
        zx_boolean(zx_truth(init_field(r, input, "javascriptURLs", zx_boolean(1)))));
    ZxValue data = init_field(r, input, "dataAttributes", zx_void());
    if (data.type != ZX_VOID || allow.type != ZX_VOID) {
      put(r, output, "dataAttributes",
          zx_boolean(data.type == ZX_VOID || zx_truth(data)));
    }
  }
  if (allow.type == ZX_VOID) {
    put(r, output, "removeAttributes", sanitizer_list(r, remove, 0, 0));
  }
}

static size_t sanitizer_pi_find(ZxRuntime *r, ZxValue list, ZxValue target) {
  for (size_t i = 0; i < list.heap->length; i++) {
    if (zx_same_value(field(r, list.heap->items[i], "target"), target)) {
      return i;
    }
  }
  return SIZE_MAX;
}

static int sanitizer_pi_change(ZxRuntime *r, ZxValue config, ZxValue item, int allow) {
  ZxValue target =
      item.type == ZX_STRING ? item : init_field(r, item, "target", zx_void());
  if (target.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Missing processing instruction target");
  }
  target = zx_text(r, target);
  ZxValue list = field(r, config, "processingInstructions");
  int positive = list.type == ZX_ARRAY;
  if (!positive) {
    list = field(r, config, "removeProcessingInstructions");
  }
  size_t index = sanitizer_pi_find(r, list, target);
  if ((index != SIZE_MAX) == (positive == allow)) {
    return 0;
  }
  if (index != SIZE_MAX) {
    remove_index(list, index);
  } else {
    ZxValue entry = zx_object(r, NULL, NULL, 0);
    put(r, entry, "target", target);
    push(r, list, entry);
  }
  return 1;
}

static ZxValue sanitizer_config(ZxRuntime *r, ZxValue input) {
  if (input.type != ZX_OBJECT && input.type != ZX_VOID && input.type != ZX_NULL) {
    dom_exception(r, "TypeError", "Invalid sanitizer configuration");
  }
  ZxValue config = zx_object(r, NULL, NULL, 0);
  ZxRoots keep = {r->roots, &config, 1};
  r->roots = &keep;
  sanitizer_attributes(r, config, input, 1);
  ZxValue allow = init_field(r, input, "elements", zx_void()),
          remove = init_field(r, input, "removeElements", zx_void());
  if (allow.type != ZX_VOID && remove.type != ZX_VOID) {
    dom_exception(r, "TypeError", "Conflicting element lists");
  }
  int include = allow.type != ZX_VOID;
  ZxValue items = sanitizer_list(r, include ? allow : remove, 1, include);
  put(r, config, include ? "elements" : "removeElements", items);
  ZxValue pi = init_field(r, input, "processingInstructions", zx_void());
  ZxValue excluded = init_field(r, input, "removeProcessingInstructions", zx_void());
  int positive = pi.type != ZX_VOID;
  if (positive && excluded.type != ZX_VOID) {
    dom_exception(r, "TypeError", "Conflicting processing instruction lists");
  }
  if (!positive) {
    pi = excluded;
  }
  if (pi.type != ZX_VOID && pi.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Expected a processing instruction list");
  }
  put(r, config, positive ? "processingInstructions" : "removeProcessingInstructions",
      zx_array(r, NULL, 0));
  for (size_t i = 0; pi.type == ZX_ARRAY && i < pi.heap->length; i++) {
    if (!sanitizer_pi_change(r, config, pi.heap->items[i], positive)) {
      dom_exception(r, "TypeError", "Duplicate processing instruction");
    }
  }
  ZxValue unwrap = init_field(r, input, "replaceWithChildrenElements", zx_void());
  if (unwrap.type != ZX_VOID) {
    ZxValue list = sanitizer_list(r, unwrap, 1, 0);
    put(r, config, "replaceWithChildrenElements", list);
    for (size_t i = 0; i < list.heap->length; i++) {
      if (sanitizer_contains(r, items, list.heap->items[i])) {
        dom_exception(r, "TypeError", "Conflicting element replacement");
      }
    }
  }
  r->roots = keep.parent;
  return config;
}

/* An entry belongs to at most one of the allow, remove and unwrap lists.
 * With a negative list, allowing a name simply removes its exclusion. */
static int sanitizer_change(ZxRuntime *r, ZxValue config, ZxValue value, int element,
                            int action) {
  const char *names[] = {element ? "elements" : "attributes",
                         element ? "removeElements" : "removeAttributes",
                         "replaceWithChildrenElements"};
  ZxValue item = sanitizer_name(r, value, element, element && action == 0);
  ZxRoots keep = {r->roots, &item, 1};
  r->roots = &keep;
  int changed = 0;
  for (int i = 0; i < (element ? 3 : 2); i++) {
    ZxValue list = field(r, config, names[i]);
    if (i == 2 && action == 2 && list.type == ZX_VOID) {
      list = zx_array(r, NULL, 0);
      put(r, config, names[i], list);
    }
    if (list.type != ZX_ARRAY) {
      continue;
    }
    size_t at =
        sanitizer_find(r, list, field(r, item, "name"), field(r, item, "namespace"));
    if (i == action && at == SIZE_MAX) {
      push(r, list, item);
      changed = 1;
    } else if (i != action && at != SIZE_MAX) {
      remove_index(list, at);
      changed = 1;
    }
  }
  r->roots = keep.parent;
  return changed;
}

static void sanitizer_remove_unsafe(ZxRuntime *r, ZxValue config) {
  put(r, config, "javascriptURLs", zx_boolean(0));
  const char *elements[] = {"script", "iframe", "object", "embed", "frame", "frameset"};
  for (size_t i = 0; i < sizeof elements / sizeof *elements; i++) {
    sanitizer_change(r, config, zx_utf8(r, elements[i]), 1, 1);
  }
}

static ZxValue sanitizer_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  ZxValue *s = webidl_state(r, a[0], HOST_SANITIZER_KEY).heap->items;
  char method[64];
  member_name(args[0], method);
  if (!strcmp(method, "get")) {
    /* Return a fresh Web IDL dictionary in member order after mutations. */
    const char *names[] = {"attributes",
                           "comments",
                           "dataAttributes",
                           "elements",
                           "javascriptURLs",
                           "processingInstructions",
                           "removeAttributes",
                           "removeElements",
                           "removeProcessingInstructions",
                           "replaceWithChildrenElements"};
    ZxValue result = zx_object(r, NULL, NULL, 0);
    ZxRoots keep = {r->roots, &result, 1};
    r->roots = &keep;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
      ZxValue value = field(r, s[0], names[i]);
      if (value.type != ZX_VOID) {
        put(r, result, names[i], clone_value(r, value));
      }
    }
    r->roots = keep.parent;
    return result;
  }
  if (!strcmp(method, "removeUnsafe")) {
    sanitizer_remove_unsafe(r, s[0]);
    s[1] = zx_boolean(1);
    return zx_void();
  }
  if (args[1].heap->length < 2) {
    dom_exception(r, "TypeError", "Missing sanitizer argument");
  }
  if (!strcmp(method, "setJavascriptURLs")) {
    int allow = zx_truth(a[1]);
    if (allow == zx_truth(field(r, s[0], "javascriptURLs"))) {
      return zx_boolean(0);
    }
    put(r, s[0], "javascriptURLs", zx_boolean(allow));
    return zx_boolean(1);
  }
  if (!strncmp(method, "set", 3)) {
    put(r, s[0], !strcmp(method, "setComments") ? "comments" : "dataAttributes",
        zx_boolean(zx_truth(a[1])));
    return zx_void();
  }
  if (strstr(method, "ProcessingInstruction")) {
    return zx_boolean(sanitizer_pi_change(r, s[0], a[1], method[0] == 'a'));
  }
  int element = strstr(method, "Element") != NULL;
  int action = !strncmp(method, "allow", 5) ? 0 : !strncmp(method, "remove", 6) ? 1 : 2;
  return zx_boolean(sanitizer_change(r, s[0], a[1], element, action));
}

static int sanitizer_default(ZxRuntime *r, ZxValue value) {
  return value.type == ZX_VOID || zx_same_value(value, zx_utf8(r, "default"));
}

static ZxValue sanitizer(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  ZxValue input = count ? args[0] : zx_void();
  int preset = sanitizer_default(r, input);
  ZxValue config = sanitizer_config(r, preset ? zx_void() : input);
  ZxRoots keep = {r->roots, &config, 1};
  r->roots = &keep;
  if (preset) {
    put(r, config, "comments", zx_boolean(0));
    put(r, config, "dataAttributes", zx_boolean(0));
    sanitizer_remove_unsafe(r, config);
  }
  ZxValue data[] = {config, zx_boolean(preset)};
  ZxValue result = webidl_instance(r, HOST_SANITIZER_KEY, "Sanitizer",
                                   zx_array(r, data, 2), field(r, fn, "prototype"));
  r->roots = keep.parent;
  return result;
}

static void sanitizer_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue ctor = zx_native_closure(r, sanitizer, NULL, 0);
  put(r, fields, "Sanitizer", ctor);
  give_prototype(r, ctor, zx_utf8(r, "Sanitizer"));
  ZxValue proto = field(r, ctor, "prototype");
  const char *methods[] = {"get",
                           "removeUnsafe",
                           "allowProcessingInstruction",
                           "removeProcessingInstruction",
                           "allowElement",
                           "removeElement",
                           "allowAttribute",
                           "removeAttribute",
                           "replaceElementWithChildren",
                           "setComments",
                           "setDataAttributes",
                           "setJavascriptURLs"};
  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    om_method(r, proto, methods[i], sanitizer_member, zx_utf8(r, methods[i]), i >= 2);
  }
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

static int sanitizer_attribute_allowed(ZxRuntime *r, ZxValue config, ZxValue local,
                                       Node *node, const char *key) {
  const char *name;
  const char *uri = attribute_namespace(node, key, &name);
  ZxValue ns = uri ? zx_utf8(r, uri) : zx_null(), attr = zx_utf8(r, name);
  ZxValue allow = field(r, config, "attributes"),
          data = field(r, config, "dataAttributes");
  int custom = !uri && !strncmp(key, "data-", 5);
  if (sanitizer_find(r, field(r, config, "removeAttributes"), attr, ns) != SIZE_MAX) {
    return 0;
  }
  int allowed =
      sanitizer_find(r, allow, attr, ns) != SIZE_MAX || (custom && zx_truth(data));
  if (local.type == ZX_OBJECT) {
    if (sanitizer_find(r, field(r, local, "removeAttributes"), attr, ns) != SIZE_MAX) {
      return 0;
    }
    ZxValue own = field(r, local, "attributes");
    if (own.type == ZX_ARRAY) {
      return allowed || sanitizer_find(r, own, attr, ns) != SIZE_MAX;
    }
  }
  return allowed || (allow.type != ZX_ARRAY &&
                     !(custom && data.type != ZX_VOID && !zx_truth(data)));
}

/* Work in a detached tree. In safe mode a custom configuration can narrow
 * the filter, but cannot re-enable active content. */
static void sanitize_children(ZxRuntime *r, Node *fragment, ZxValue config, int safe) {
  ZxValue allow = field(r, config, "elements"),
          remove = field(r, config, "removeElements"),
          replacements = field(r, config, "replaceWithChildrenElements");
  for (Node *node = first(fragment), *after; node; node = after) {
    after = next(node);
    if (node->html.type == HTML_PROCESSING_INSTRUCTION) {
      ZxValue list = field(r, config, "processingInstructions");
      int positive = list.type == ZX_ARRAY;
      if (!positive) {
        list = field(r, config, "removeProcessingInstructions");
      }
      if (list.type == ZX_ARRAY &&
          (sanitizer_pi_find(r, list, zx_utf8(r, node->html.name)) != SIZE_MAX) ==
              positive) {
        continue;
      }
    }
    if (node->html.type == HTML_TEXT || node->html.type == HTML_DOCTYPE ||
        (node->html.type == HTML_COMMENT && zx_truth(field(r, config, "comments")))) {
      continue;
    }
    if (node->html.type != HTML_ELEMENT ||
        (safe &&
         (node->html.ns != HTML_NS_HTML ||
          element_in(node, "script iframe frame frameset object embed base link meta "
                           "style noscript noembed noframes xmp plaintext")))) {
      detach(r, node);
      continue;
    }
    ZxValue name = zx_utf8(r, node->html.name), ns = zx_utf8(r, dom_namespace(node));
    size_t index = sanitizer_find(r, allow, name, ns);
    Node *children = node->html.template_content ? unwrap(node->content) : node;
    if (sanitizer_find(r, replacements, name, ns) != SIZE_MAX) {
      sanitize_children(r, children, config, safe);
      insert_fragment(r, fragment, node, children);
      detach(r, node);
      continue;
    }
    if ((allow.type == ZX_ARRAY && index == SIZE_MAX) ||
        sanitizer_find(r, remove, name, ns) != SIZE_MAX) {
      detach(r, node);
      continue;
    }
    ZxValue local = index == SIZE_MAX ? zx_void() : allow.heap->items[index];
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      const char *key = a->name;
      int navigating =
          (!strcmp(key, "href") && element_in(node, "a area")) ||
          (!strcmp(key, "xlink:href") && element_in(node, "a")) ||
          (!strcmp(key, "action") && element_in(node, "form")) ||
          (!strcmp(key, "formaction") && element_in(node, "input button")) ||
          (!strcmp(key, "src") && element_in(node, "iframe frame"));
      if ((navigating && !zx_truth(field(r, config, "javascriptURLs")) &&
           script_url(a->value)) ||
          (safe && (!strncasecmp(key, "on", 2) || token_in("srcdoc style is", key) ||
                    (token_in("href src action formaction xlink:href", key) &&
                     script_url(a->value)))) ||
          !sanitizer_attribute_allowed(r, config, local, node, key)) {
        write_attribute(r, node, key, zx_void(), 1);
      }
    }
    sanitize_children(r, children, config, safe);
  }
}

static ZxValue sanitizer_options(ZxRuntime *r, ZxValue options, int *safe) {
  ZxValue option = init_field(r, options, "sanitizer", zx_void());
  if (!*safe && option.type == ZX_VOID) {
    return zx_void();
  }
  ZxValue config;
  if (sanitizer_default(r, option)) {
    config = sanitizer_config(r, zx_void());
    put(r, config, "comments", zx_boolean(0));
    put(r, config, "dataAttributes", zx_boolean(0));
    *safe = 1;
  } else {
    ZxValue keys[] = {option, host_state(r).heap->items[HOST_SANITIZER_KEY]};
    ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
    if (state.type == ZX_ARRAY) {
      config = state.heap->items[0];
      *safe |= zx_truth(state.heap->items[1]);
    } else {
      config = sanitizer_config(r, option);
    }
  }
  return config;
}

static ZxValue parse_document_html(ZxRuntime *r, const ZxValue *args, size_t count,
                                   int safe) {
  if (!count) {
    dom_exception(r, "TypeError", "markup required");
  }
  ZxValue config = sanitizer_options(r, count > 1 ? args[1] : zx_void(), &safe);
  ZxValue held[] = {config, zx_void()};
  ZxRoots keep = {r->roots, held, 2};
  r->roots = &keep;
  Node *doc = parse_html_document(r, zx_text(r, args[0]));
  held[1] = doc->self;
  if (config.type != ZX_VOID) {
    sanitize_children(r, doc, config, safe);
  }
  r->roots = keep.parent;
  return doc->self;
}

static ZxValue parse_html_unsafe(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  return parse_document_html(r, args, count, 0);
}

static ZxValue parse_html_safe(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  return parse_document_html(r, args, count, 1);
}

enum HtmlPlacement {
  HTML_SET,
  HTML_APPEND,
  HTML_PREPEND,
  HTML_BEFORE,
  HTML_AFTER,
  HTML_REPLACE
};

static enum HtmlPlacement html_placement(const char *method) {
  if (!strncmp(method, "stream", 6)) {
    method += 6;
  }
  if (!strncasecmp(method, "append", 6)) {
    return HTML_APPEND;
  }
  if (!strncasecmp(method, "prepend", 7)) {
    return HTML_PREPEND;
  }
  if (!strncasecmp(method, "before", 6)) {
    return HTML_BEFORE;
  }
  if (!strncasecmp(method, "after", 5)) {
    return HTML_AFTER;
  }
  if (!strncasecmp(method, "replaceWith", 11)) {
    return HTML_REPLACE;
  }
  return HTML_SET;
}

static void set_html(ZxRuntime *r, Node *node, const ZxValue *args, size_t count,
                     int safe, enum HtmlPlacement where) {
  if (!count) {
    dom_exception(r, "TypeError", "markup required");
  }
  Node *owner = where >= HTML_BEFORE ? parent(node) : node;
  if (!owner) {
    return;
  }
  if (owner->html.type == HTML_DOCUMENT) {
    dom_exception(r, "NoModificationAllowedError",
                  "document cannot be an insertion parent");
  }
  ZxValue config = sanitizer_options(r, count > 1 ? args[1] : zx_void(), &safe);
  int run = !safe && count > 1 && args[1].type == ZX_OBJECT &&
            zx_truth(field(r, args[1], "runScripts"));
  if (!run && config.type == ZX_VOID && where == HTML_SET) {
    replace_content(r, node, args[0], 1);
    return;
  }
  ZxValue held[] = {config, owner->self, zx_void(), zx_void()};
  ZxRoots keep = {r->roots, held, 4};
  r->roots = &keep;
  Node *context =
      owner->shadow_host.type == ZX_USERDATA ? unwrap(owner->shadow_host) : owner;
  if (context->html.type != HTML_ELEMENT) {
    context = create_element(r, zx_utf8(r, "body"));
  }
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, args[0], &length);
  HtmlDocument *parsed = config.type == ZX_VOID
                             ? html_parse_markup(&context->html, bytes, length, 1)
                             : html_fragment_parse(&context->html, bytes, length);
  free(bytes);
  Node *fragment = import_tree(r, parsed);
  if (!run) {
    idle_scripts(fragment);
  }
  held[2] = fragment->self;
  if (config.type != ZX_VOID) {
    sanitize_children(r, fragment, config, safe);
  }
  if (run) {
    held[3] = zx_array(r, NULL, 0);
    for (Node *n = first(fragment); n; n = following(fragment, n)) {
      if (element_in(n, "script")) {
        push(r, held[3], n->self);
      }
    }
  }
  if (where < HTML_BEFORE && owner->html.template_content) {
    owner = unwrap(owner->content);
  }
  if (where == HTML_SET) {
    replace_children(r, owner, fragment);
  } else {
    if (where >= HTML_BEFORE && parent(node) != owner) {
      dom_exception(r, "NotFoundError", "insertion reference was moved");
    }
    Node *before = where == HTML_APPEND    ? NULL
                   : where == HTML_PREPEND ? first(owner)
                   : where == HTML_AFTER   ? next(node)
                                           : node;
    changes_begin(r, owner);
    insert_fragment(r, owner, before, fragment);
    if (where == HTML_REPLACE) {
      detach(r, node);
    }
    changes_end(r);
    if (where == HTML_REPLACE) {
      custom_tree(r, node, 0);
    }
  }
  custom_tree(r, owner, 0);
  if (run) {
    for (size_t i = 0; i < held[3].heap->length; i++) {
      script_connected(r, unwrap(held[3].heap->items[i]));
    }
  }
  r->roots = keep.parent;
}
