/* getHTML can include selected shadow roots. Build a read-only view for the
 * regular HTML serializer without inserting templates into the live DOM. */
typedef struct {
  HtmlParser parser;
  ZxValue selected;
  int serializable;
} ShadowMarkup;

static void shadow_attribute(ShadowMarkup *view, HtmlNode *node, const char *name,
                             const char *value) {
  HtmlAttribute *attr = html_allocate(&view->parser, sizeof *attr);
  *attr = (HtmlAttribute){.name = name, .value = value, .next = node->attributes};
  node->attributes = attr;
}

static const HtmlNode *shadow_children(ShadowMarkup *view, Node *node, unsigned depth) {
  if (depth > 1024) {
    longjmp(view->parser.allocation_failure, 1);
  }
  const HtmlNode *head = NULL, **end = &head;
  Node *shadow = zx_userdata_data(node->shadow, &node_class);
  if (shadow && ((view->serializable && shadow->serializable) ||
                 (view->selected.type == ZX_ARRAY &&
                  token_index(view->selected, shadow->self) >= 0))) {
    HtmlNode *tag = html_allocate(&view->parser, sizeof *tag);
    *tag = (HtmlNode){.type = HTML_ELEMENT, .name = "template"};
    if (shadow->shadow_clonable) {
      shadow_attribute(view, tag, "shadowrootclonable", "");
    }
    if (shadow->serializable) {
      shadow_attribute(view, tag, "shadowrootserializable", "");
    }
    if (shadow->delegates_focus) {
      shadow_attribute(view, tag, "shadowrootdelegatesfocus", "");
    }
    shadow_attribute(view, tag, "shadowrootmode",
                     node->shadow_closed ? "closed" : "open");
    tag->first_child = shadow_children(view, shadow, depth + 1);
    *end = tag;
    end = &tag->next_sibling;
  }
  if (node->html.template_content) {
    node = unwrap(node->content);
  }
  for (Node *child = first(node); child; child = next(child)) {
    HtmlNode *item = html_allocate(&view->parser, sizeof *item);
    *item = child->html;
    item->template_content = NULL;
    item->first_child = shadow_children(view, child, depth + 1);
    item->next_sibling = NULL;
    *end = item;
    end = &item->next_sibling;
  }
  return head;
}

static ZxValue get_html(ZxRuntime *r, Node *node, ZxValue options) {
  if (options.type == ZX_VOID || options.type == ZX_NULL) {
    return read_node(r, node, "innerHTML", zx_void());
  }
  if (!webidl_object(options)) {
    dom_exception(r, "TypeError", "Expected GetHTMLOptions");
  }
  ShadowMarkup view = {0};
  view.serializable = zx_truth(field(r, options, "serializableShadowRoots"));
  view.selected = field(r, options, "shadowRoots");
  if (view.selected.type != ZX_VOID) {
    if (!webidl_object(view.selected) ||
        zx_get(r, view.selected, well_known(r, "iterator")).type != ZX_FUNCTION) {
      dom_exception(r, "TypeError", "Expected a sequence of shadow roots");
    }
    view.selected = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &view.selected, 1);
    for (size_t i = 0; i < view.selected.heap->length; i++) {
      Node *root = zx_userdata_data(view.selected.heap->items[i], &node_class);
      if (!root || root->shadow_host.type != ZX_USERDATA) {
        dom_exception(r, "TypeError", "Expected a shadow root");
      }
    }
  }
  if (!view.serializable && !slot_count(view.selected)) {
    return read_node(r, node, "innerHTML", zx_void());
  }
  HtmlDocument *storage = calloc(1, sizeof *storage);
  if (!storage) {
    zx_error("out of memory");
  }
  view.parser.document = storage;
  if (setjmp(view.parser.allocation_failure)) {
    html_document_free(storage);
    zx_error("cannot build shadow markup");
  }
  HtmlNode fragment = {.type = HTML_DOCUMENT_FRAGMENT,
                       .first_child = shadow_children(&view, node, 0)};
  size_t size;
  char *bytes = html_serialize_children(&fragment, &size);
  html_document_free(storage);
  if (!bytes) {
    zx_error("cannot serialize HTML");
  }
  ZxValue value = zx_utf8_bytes(r, bytes, size);
  free(bytes);
  return value;
}
