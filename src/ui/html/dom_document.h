/* What a document can make and answer beside its tree. */

/* `document.implementation.createDocumentType(name, publicId, systemId)` */
static ZxValue create_doctype(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  need_arguments(r, "DOMImplementation", "createDocumentType", count, 3);
  Node *type = allocate_node(r, HTML_DOCTYPE);
  type->html.name = type->name = zx_to_utf8(r, zx_text(r, args[0]));
  /* These two hold the names of other nodes. */
  type->html.public_id = type->uri = zx_to_utf8(r, zx_text(r, args[1]));
  type->html.system_id = type->prefix = zx_to_utf8(r, zx_text(r, args[2]));
  return type->self;
}

/* `document.implementation.createDocument(space, name, doctype)` */
static ZxValue create_document(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  static const char *const type = "DOMImplementation", *const method = "createDocument";
  need_arguments(r, type, method, count, 2);
  Node *doc = allocate_node(r, HTML_DOCUMENT),
       *doctype = count > 2 ? zx_userdata_data(args[2], &node_class) : NULL;
  if (count > 2 && args[2].type != ZX_NULL && args[2].type != ZX_VOID &&
      (!doctype || doctype->html.type != HTML_DOCTYPE)) {
    failed(r, "TypeError", type, method, "parameter 3 is not of type 'DocumentType'.");
  }
  doc->xml = 1;
  char *space = args[0].type == ZX_NULL ? NULL : zx_to_utf8(r, zx_text(r, args[0]));
  const char *mime = !space ? "application/xml"
                     : !strcmp(space, "http://www.w3.org/1999/xhtml")
                         ? "application/xhtml+xml"
                     : !strcmp(space, "http://www.w3.org/2000/svg") ? "image/svg+xml"
                                                                    : "application/xml";
  doc->mime = strdup(mime);
  free(space);
  if (doctype) {
    append(r, doc, doctype);
  }
  ZxValue name = args[1].type == ZX_NULL ? zx_utf8(r, "") : zx_text(r, args[1]);
  if (name.heap->length) {
    append(r, doc, element_in_space(r, args[0], name));
  }
  return doc->self;
}

static ZxValue has_feature(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)r;
  (void)fn;
  (void)args;
  (void)count;
  return zx_boolean(1);
}

static ZxValue document_implementation(ZxRuntime *r, Node *document) {
  if (document->implementation.type == ZX_VOID) {
    ZxValue made = zx_object(r, NULL, NULL, 0);
    link_parent(
        r, made,
        node_prototype(r, active_document(r), node_class_named("DOMImplementation")));
    put(r, made, "createHTMLDocument",
        zx_native_closure(r, create_html_document, NULL, 0));
    put(r, made, "createDocument", zx_native_closure(r, create_document, NULL, 0));
    put(r, made, "createDocumentType", zx_native_closure(r, create_doctype, NULL, 0));
    put(r, made, "hasFeature", zx_native_closure(r, has_feature, NULL, 0));
    document->implementation = made;
  }
  return document->implementation;
}

static ZxValue create_instruction(ZxRuntime *r, const ZxValue *args, size_t count) {
  static const char *const type = "Document", *const method =
                                                  "createProcessingInstruction";
  need_arguments(r, type, method, count, 2);
  char *name = zx_to_utf8(r, zx_text(r, args[0])),
       *data = zx_to_utf8(r, zx_text(r, args[1])), why[200] = "";
  if (!*name || strpbrk(name, " \t\n\r\f/=>?") || strchr("-.0123456789", *name)) {
    snprintf(why, sizeof why, "The target provided ('%.100s') is not a valid name.",
             name);
  } else if (strstr(data, "?>")) {
    snprintf(why, sizeof why, "The data provided ('%.100s') contains '?>'.", data);
  }
  free(data);
  if (*why) {
    free(name);
    failed(r, "InvalidCharacterError", type, method, why);
  }
  Node *node = data_node(r, HTML_PROCESSING_INSTRUCTION, zx_text(r, args[1]));
  node->html.name = node->name = name;
  return node->self;
}

static void set_document_body(ZxRuntime *r, Node *doc, ZxValue value) {
  Node *body = zx_userdata_data(value, &node_class);
  Node *html = zx_userdata_data(find_element(doc, "html", 0), &node_class);
  if (!body || !element_in(body, "body frameset") || !html || parent(html) != doc) {
    dom_exception(r, "HierarchyRequestError", "Invalid document body");
  }
  Node *old = first(html);
  while (old && !element_in(old, "body frameset")) {
    old = next(old);
  }
  if (old != body) {
    insert_node(r, html, body, old ? next(old) : NULL, old);
  }
}

/* importNode and adoptNode */
static ZxValue take_node(ZxRuntime *r, Node *doc, const char *method,
                         const ZxValue *args, size_t count) {
  static const char *const type = "Document";
  int adopts = !strcmp(method, "adoptNode");
  need_arguments(r, type, method, count, 1);
  Node *node = node_argument(r, args, 1, type, method);
  int root = node->shadow_host.type == ZX_USERDATA;
  const char *said = root     ? "a shadow root"
                     : adopts ? "of type '#document'"
                              : "a document";
  if (node->html.type == HTML_DOCUMENT || root) {
    char why[200];
    snprintf(why, sizeof why,
             root && adopts ? "The node provided is a shadow root, which may not be "
                              "adopted."
                            : "The node provided is %s, which may not be %s.",
             said, adopts ? "adopted" : "imported");
    failed(r, root && adopts ? "HierarchyRequestError" : "NotSupportedError", type,
           method, why);
  }
  if (adopts) {
    remove_node(r, node);
    node->detached_document = doc->self;
    return node->self;
  }
  ZxValue registry = zx_void();
  int deep = count > 1 && zx_truth(args[1]);
  if (count > 1 && args[1].type == ZX_OBJECT) {
    registry = field(r, args[1], "customElementRegistry");
    deep = !zx_truth(field(r, args[1], "selfOnly"));
  }
  Node *copy = clone_tree(r, node, deep);
  copy->detached_document = doc->self;
  for (Node *n = copy; n && registry.type == ZX_USERDATA; n = following(copy, n)) {
    if (custom_registry(n).type == ZX_NULL) {
      n->registry = registry;
    }
  }
  custom_tree(r, copy, 0);
  return copy->self;
}

/* The local time as in document.lastModified. */
static ZxValue modified_text(ZxRuntime *r) {
  char text[64];
  time_t now = time(NULL);
  struct tm *local = localtime(&now);
  strftime(text, sizeof text, "%m/%d/%Y %H:%M:%S", local);
  return zx_utf8(r, text);
}

/* The attribute of body that an old property of the document stands for, or NULL. */
static const char *document_color(const char *name) {
  static const char *const known[][2] = {{"fgColor", "text"},
                                         {"linkColor", "link"},
                                         {"vlinkColor", "vlink"},
                                         {"alinkColor", "alink"},
                                         {"bgColor", "bgcolor"}};
  for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
    if (!strcmp(name, known[i][0])) {
      return known[i][1];
    }
  }
  return NULL;
}

/* Properties of a document that are not about its tree, or nothing. */
static ZxValue read_document(ZxRuntime *r, Node *node, const char *name) {
  if (!strcmp(name, "implementation")) {
    return document_implementation(r, node);
  }
  if (!strcmp(name, "currentScript")) {
    return node->current_script.type == ZX_USERDATA ? node->current_script : zx_null();
  }
  if (!strcmp(name, "scrollingElement")) {
    return find_element(node, standard_document(node) ? "html" : "body", 0);
  }
  if (!strcmp(name, "referrer")) {
    return zx_utf8(r, "");
  }
  if (!strcmp(name, "domain")) {
    return node->window.type == ZX_VOID
               ? zx_utf8(r, "")
               : field(r, field(r, node->window, "location"), "hostname");
  }
  if (!strcmp(name, "lastModified")) {
    return modified_text(r);
  }
  if (!strcmp(name, "dir")) {
    ZxValue root = find_element(node, "html", 0);
    return root.type == ZX_NULL ? zx_utf8(r, "") : field(r, root, "dir");
  }
  if (document_color(name)) {
    ZxValue body = find_element(node, "body", 0);
    const char *text =
        body.type == ZX_NULL ? NULL : attribute(unwrap(body), document_color(name));
    return zx_utf8(r, text ? text : "");
  }
  if (token_in("xmlEncoding xmlVersion rootElement pointerLockElement "
               "pictureInPictureElement",
               name)) {
    return !strcmp(name, "xmlVersion") && node->xml ? zx_utf8(r, "1.0") : zx_null();
  }
  if (token_in("xmlStandalone wasDiscarded prerendering fullscreen "
               "pictureInPictureEnabled",
               name)) {
    return zx_boolean(0);
  }
  return zx_void();
}

/* Writes such a property. Returns 0 for others. */
static int write_document(ZxRuntime *r, Node *node, const char *name, ZxValue value) {
  /* LegacyLenientSetter ignores writes, without overriding the feature policy. */
  if (!strcmp(name, "fullscreenEnabled")) {
    return 1;
  }
  const char *color = document_color(name);
  if (color || !strcmp(name, "dir")) {
    ZxValue owner = find_element(node, color ? "body" : "html", 0);
    if (owner.type != ZX_NULL) {
      write_attribute(r, unwrap(owner), color ? color : name,
                      value.type == ZX_NULL ? zx_utf8(r, "") : zx_text(r, value), 0);
    }
    return 1;
  }
  return 0;
}

/* Same-origin frames share the session cookie jar of their active top-level
 * document. This host cannot prompt to grant access to a partitioned jar. */
static ZxValue document_storage_access(ZxRuntime *r, Node *doc, int request) {
  int allowed = 1;
  for (;;) {
    if (doc->html.type != HTML_DOCUMENT || doc->window.type == ZX_VOID || doc->closed) {
      return zx_promise_reject(
          r, zx_promise_new(r),
          dom_error(r, "InvalidStateError", "Document is not fully active"));
    }
    if (doc->isolated || doc->opaque_origin) {
      allowed = 0;
    }
    if (doc->frame.type != ZX_USERDATA) {
      break;
    }
    doc = tree_root(unwrap(doc->frame));
  }
  ZxValue url = document_url(r, doc);
  ZxValue protocol = url_part(r, url, "protocol");
  allowed = allowed &&
            (zx_same_value(protocol, zx_utf8(r, "https:")) ||
             zx_same_value(protocol, zx_utf8(r, "http:"))) &&
            url_part(r, url, "hostname").heap->length;
  if (request && !allowed) {
    return zx_promise_reject(
        r, zx_promise_new(r),
        dom_error(r, "NotAllowedError", "Unpartitioned storage is unavailable"));
  }
  return zx_promise_resolve(r, zx_promise_new(r),
                            request ? zx_void() : zx_boolean(allowed));
}

/* The methods of a document. Returns 0 for one that read_node answers for. */
static int call_document(ZxRuntime *r, Node *node, const char *name,
                         const ZxValue *args, size_t count, ZxValue *result) {
  if (token_in("createTreeWalker createNodeIterator", name)) {
    *result = create_walk(r, name, args, count);
  } else if (!strncmp(name, "createAttribute", 15)) {
    *result = create_attr(r, node, name, args, count);
  } else if (!strcmp(name, "createProcessingInstruction")) {
    *result = create_instruction(r, args, count);
  } else if (!strcmp(name, "createCDATASection")) {
    need_arguments(r, "Document", name, count, 1);
    if (!node->xml) {
      failed(r, "NotSupportedError", "Document", name,
             "This operation is not supported for HTML documents.");
    }
    Node *section = text_node(r, zx_text(r, args[0]));
    section->cdata = 1;
    section->detached_document = node->self;
    *result = section->self;
  } else if (token_in("importNode adoptNode", name)) {
    *result = take_node(r, node, name, args, count);
  } else if (token_in("hasStorageAccess requestStorageAccess", name)) {
    *result = document_storage_access(r, node, !strcmp(name, "requestStorageAccess"));
  } else if (!strcmp(name, "hasFocus")) {
    *result = zx_boolean(node->self.heap == host_state(r).heap->items[0].heap);
  } else if (token_in("queryCommandSupported queryCommandEnabled queryCommandState "
                      "queryCommandIndeterm queryCommandValue execCommand",
                      name)) {
    need_arguments(r, "Document", name, count, 1);
    zx_text(r, args[0]);
    if (node->xml) {
      failed(r, "InvalidStateError", "Document", name,
             "This operation is only supported on HTML documents.");
    }
    /* This host edits no text by command. Unsupported commands have an
     * empty string value and no enabled, active or indeterminate state. */
    *result = !strcmp(name, "queryCommandValue") ? zx_utf8(r, "") : zx_boolean(0);
  } else if (!token_in("clear captureEvents releaseEvents exitPointerLock", name)) {
    return 0;
  }
  return 1;
}
