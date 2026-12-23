/* Parse into an independent tree before touching live links. Nodes retain their
 * source arena after insertion and existing siblings retain their identity. */
static Node *parse_fragment(ZxRuntime *r, Node *context, ZxValue value) {
  if (!context || context->html.type != HTML_ELEMENT || element_in(context, "html")) {
    context = create_element(r, zx_utf8(r, "body"));
  }
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, value, &length);
  HtmlDocument *parsed = html_parse_markup(&context->html, bytes, length, 1);
  free(bytes);
  return import_tree(r, parsed);
}

static void insert_fragment(ZxRuntime *r, Node *owner, Node *before, Node *fragment) {
  if (!before) {
    append(r, owner, fragment);
    return;
  }
  while (first(fragment)) {
    Node *child = first(fragment);
    detach(r, child);
    child->html.parent = &owner->html;
    child->previous = before->previous;
    if (child->previous) {
      child->previous->html.next_sibling = &child->html;
    } else {
      owner->html.first_child = &child->html;
    }
    child->html.next_sibling = &before->html;
    before->previous = child;
    options_changed(owner, child);
    mutation_children(r, owner, child, 1, child->previous, next(child));
  }
}

/* METHOD of insertAdjacent… got a word that names no place. */
static _Noreturn void wrong_position(ZxRuntime *r, const char *method,
                                     const char *position) {
  char message[256];
  snprintf(message, sizeof message,
           "Failed to execute '%s' on 'Element': The value provided ('%s') is not one "
           "of 'beforeBegin', 'afterBegin', 'beforeEnd', or 'afterEnd'.",
           method, position);
  dom_exception(r, "SyntaxError", message);
}

static void insert_markup(ZxRuntime *r, Node *node, const char *position,
                          ZxValue markup) {
  Node *owner = node, *before = NULL;
  if (node->html.type != HTML_ELEMENT) {
    zx_error("markup insertion requires an element");
  }
  if (!position || !strcasecmp(position, "beforebegin") ||
      !strcasecmp(position, "afterend")) {
    owner = parent(node);
    if (!owner && !position) {
      return;
    }
    if (!owner || owner->html.type == HTML_DOCUMENT) {
      dom_exception(r, "NoModificationAllowedError",
                    !position
                        ? "Failed to set the 'outerHTML' property on 'Element': "
                          "This element's parent is of type '#document', which is "
                          "not an element node."
                        : "Failed to execute 'insertAdjacentHTML' on 'Element': "
                          "The element has no parent.");
    }
    before = !position || !strcasecmp(position, "beforebegin") ? node : next(node);
  } else if (!strcasecmp(position, "afterbegin")) {
    before = first(node);
  } else if (strcasecmp(position, "beforeend")) {
    wrong_position(r, "insertAdjacentHTML", position);
  }
  if (!position && markup.type == ZX_NULL) {
    markup = zx_utf8(r, "");
  }
  Node *fragment = idle_scripts(parse_fragment(r, owner, markup));
  changes_begin(r, owner);
  insert_fragment(r, owner, before, fragment);
  if (!position) {
    detach(r, node);
  }
  changes_end(r);
  if (!position) {
    custom_tree(r, node, 0);
  }
  custom_tree(r, owner, 0);
}

static ZxValue range_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  if (count != 1) {
    zx_error("range method needs one argument");
  }
  ZxValue state = fn.heap->items[0];
  if (zx_truth(fn.heap->items[1])) {
    Node *context = unwrap(state.heap->items[0]);
    if (context->html.type == HTML_TEXT || context->html.type == HTML_COMMENT) {
      context = parent(context);
    }
    return parse_fragment(r, context, args[0])->self;
  }
  Node *target = unwrap(args[0]);
  if (target->html.type == HTML_DOCTYPE) {
    zx_error("a doctype has no selectable content");
  }
  state.heap->items[0] = target->self;
  return zx_void();
}

static ZxValue create_range(ZxRuntime *r, Node *document) {
  ZxValue state = zx_array(r, &document->self, 1);
  ZxValue select[] = {state, zx_boolean(0)}, parse[] = {state, zx_boolean(1)};
  ZxValue keys[] = {zx_utf8(r, "selectNodeContents"),
                    zx_utf8(r, "createContextualFragment")};
  ZxValue values[] = {zx_native_closure(r, range_action, select, 2),
                      zx_native_closure(r, range_action, parse, 2)};
  return zx_object(r, keys, values, 2);
}

static Node *title_element(Node *document) {
  for (Node *n = first(document); n; n = following(document, n)) {
    if (element_in(n, "title")) {
      return n;
    }
  }
  return NULL;
}

static void set_title(ZxRuntime *r, Node *document, ZxValue value) {
  Node *title = title_element(document);
  if (!title) {
    ZxValue head = find_element(document, "head", 0);
    if (head.type == ZX_NULL) {
      return;
    }
    title = create_element(r, zx_utf8(r, "title"));
    append(r, unwrap(head), title);
  }
  replace_content(r, title, zx_text(r, value), 0);
}

static ZxValue collapsed_text(ZxRuntime *r, Node *node) {
  if (!node) {
    return zx_utf8(r, "");
  }
  ZxValue text = descendant_text(r, node, element_in(node, "option"));
  size_t n = 0;
  int gap = 0;
  uint16_t *units = malloc((text.heap->length + 1) * sizeof *units);
  if (!units) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < text.heap->length; i++) {
    uint16_t c = text.heap->text[i];
    if (c < 128 && html_space((unsigned char)c)) {
      gap = n != 0;
    } else {
      if (gap) {
        units[n++] = ' ';
        gap = 0;
      }
      units[n++] = c;
    }
  }
  ZxValue result = zx_string(r, units, n);
  free(units);
  return result;
}

/* Detached documents and document.write share the HTML tree builder. XML
 * has different case, namespace and error rules and must never use it. */
static Node *parse_html_document(ZxRuntime *r, ZxValue markup) {
  size_t length;
  char *input = zx_to_utf8_bytes(r, markup, &length);
  HtmlDocument *parsed = html_document_parse(input, length);
  free(input);
  return import_tree(r, parsed);
}

static ZxValue parse_from_string(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  if (count != 2 || args[0].type != ZX_STRING || args[1].type != ZX_STRING) {
    zx_error("parseFromString requires markup and a MIME type");
  }
  char mime[64];
  member_name(args[1], mime);
  if (xml_mime(mime) || !strcmp(mime, "application/xml-dtd") ||
      !strcmp(mime, "application/xml-external-parsed-entity")) {
    size_t size;
    char *bytes = zx_to_utf8_bytes(r, args[0], &size);
    Node *doc = parse_xml_document(r, bytes, size, mime);
    free(bytes);
    return doc->self;
  }
  if (strcmp(mime, "text/html")) {
    zx_error("unsupported DOMParser MIME type %s", mime);
  }
  return parse_html_document(r, args[0])->self;
}

static ZxValue dom_parser(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)args;
  if (count) {
    zx_error("DOMParser takes no arguments");
  }
  ZxValue key = zx_utf8(r, "parseFromString"),
          parse = zx_native_closure(r, parse_from_string, NULL, 0);
  ZxValue parser = zx_object(r, &key, &parse, 1);
  link_parent(r, parser, field(r, zx_builtin(r, ZX_BUILTIN_DOM_PARSER), "prototype"));
  return parser;
}

static ZxValue parse_html_unsafe(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  if (count != 1 || args[0].type != ZX_STRING) {
    zx_error("parseHTMLUnsafe requires markup");
  }
  return parse_html_document(r, args[0])->self;
}

static Node *new_html_document(ZxRuntime *r) {
  static const char empty[] = "<!doctype html><html><head></head><body></body></html>";
  return import_tree(r, html_document_parse(empty, sizeof empty - 1));
}

static ZxValue create_html_document(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  Node *doc = new_html_document(r);
  if (count && args[0].type != ZX_VOID) {
    set_title(r, doc, args[0]);
  }
  return doc->self;
}

static ZxValue print_window(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static void script_connected(ZxRuntime *, Node *);

/* A parser-inserted script writes at its own insertion point. Keep a strong
 * reference across execution, including when the script removes itself. */
static void run_parser_scripts(ZxRuntime *r, Node *doc) {
  if (doc->window.type == ZX_VOID) {
    return;
  }
  size_t scripts = 0;
  for (Node *n = first(doc); n; n = following(doc, n)) {
    if (!element_in(n, "script") || n->script_started) {
      continue;
    }
    if (++scripts > 4096) {
      dom_exception(r, "QuotaExceededError", "too many parser scripts");
    }
    ZxRoots roots = {r->roots, &n->self, 1};
    r->roots = &roots;
    doc->stream = zx_utf8(r, "");
    doc->writing_script = 1;
    script_connected(r, n);
    doc->writing_script = 0;
    ZxValue written = doc->stream;
    doc->stream = zx_void();
    if (tree_root(n) != doc) {
      r->roots = roots.parent;
      break;
    }
    if (written.type == ZX_STRING && written.heap->length) {
      Node *owner = parent(n);
      insert_fragment(r, owner, next(n), parse_fragment(r, owner, written));
    }
    r->roots = roots.parent;
  }
}

/* Accumulate writes so character references and tokens can span calls. */
static ZxValue document_stream(ZxRuntime *r, Node *doc, const char *method,
                               const ZxValue *args, size_t count) {
  if (doc->writing_script && token_in("open close", method)) {
    return !strcmp(method, "open") ? doc->self : zx_void();
  }
  if (!strcmp(method, "close")) {
    if (doc->stream.type == ZX_STRING) {
      size_t length;
      char *bytes = zx_to_utf8_bytes(r, doc->stream, &length);
      HtmlDocument *parsed =
          html_parse_markup(NULL, bytes, length, doc->window.type != ZX_VOID);
      free(bytes);
      Node *source = import_tree(r, parsed);
      while (first(doc)) {
        detach(r, first(doc));
      }
      while (first(source)) {
        append(r, doc, first(source));
      }
      doc->stream = zx_void();
      run_parser_scripts(r, doc);
      if (doc->print_pending) {
        doc->print_pending = 0;
        zx_call(r, zx_native_closure(r, print_window, &doc->self, 1), NULL, 0);
      }
    }
    return zx_void();
  }
  if (!strcmp(method, "open") || doc->stream.type == ZX_VOID) {
    while (first(doc)) {
      detach(r, first(doc));
    }
    doc->stream = zx_utf8(r, "");
    if (!strcmp(method, "open")) {
      return doc->self;
    }
  }
  for (size_t i = 0; i < count; i++) {
    doc->stream = zx_join_strings(r, doc->stream, args[i]);
  }
  if (!strcmp(method, "writeln")) {
    doc->stream = zx_join_strings(r, doc->stream, zx_utf8(r, "\n"));
  }
  return zx_void();
}
