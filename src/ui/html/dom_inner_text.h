/* Explicit breaks are text. Block boundaries are deferred until the next
 * visible run so adjacent blocks share a break and outer breaks disappear. */
typedef struct {
  char *bytes;
  size_t length, capacity;
  int breaks, space;
} RenderedText;

static void rendered_byte(RenderedText *out, char c) {
  if (out->length == out->capacity) {
    size_t size = out->capacity ? out->capacity * 2 : 128;
    char *data = size > out->capacity ? realloc(out->bytes, size) : NULL;
    if (!data) {
      free(out->bytes);
      zx_error("cannot allocate rendered text");
    }
    out->bytes = data;
    out->capacity = size;
  }
  out->bytes[out->length++] = c;
}

static void rendered_run(RenderedText *out, char c) {
  if (out->length) {
    if (out->breaks) {
      for (int i = 0; i < out->breaks; i++) {
        rendered_byte(out, '\n');
      }
    } else if (out->space && c != '\n' && out->bytes[out->length - 1] != '\n') {
      rendered_byte(out, ' ');
    }
  }
  out->space = out->breaks = 0;
  rendered_byte(out, c);
}

static void render_text(ZxRuntime *r, Node *node, RenderedText *out, int preserve,
                        int hidden, unsigned depth) {
  if (depth > 1024) {
    free(out->bytes);
    zx_error("rendered text nesting limit exceeded");
  }
  if (node->html.type == HTML_TEXT && !hidden) {
    for (size_t i = 0; i < node->html.data_length; i++) {
      char c = node->html.data[i];
      if (!preserve && html_space((unsigned char)c)) {
        out->space = 1;
      } else {
        rendered_run(out, c);
      }
    }
    return;
  }
  if (node->html.type != HTML_ELEMENT) {
    return;
  }
  char css[512];
  author_style(r, node, NULL, "display", css);
  const char *display = *css ? css : default_display(node);
  if (!strcasecmp(display, "none")) {
    return;
  }
  int breaks =
      element_in(node, "p")
          ? 2
          : token_in("block list-item table table-row flex grid flow-root", display);
  int cell = !strcmp(display, "table-cell");
  author_style(r, node, NULL, "visibility", css);
  if (*css) {
    hidden = strcasecmp(css, "visible") != 0;
  }
  author_style(r, node, NULL, "white-space", css);
  if (*css) {
    preserve = token_in("pre pre-wrap break-spaces", css);
  } else if (element_in(node, "pre textarea xmp listing")) {
    preserve = 1;
  }
  if (element_in(node, "br") && !hidden) {
    rendered_run(out, '\n');
    return;
  }
  if (out->breaks < breaks) {
    out->breaks = breaks;
  }
  for (Node *child = first(node); child; child = next(child)) {
    render_text(r, child, out, preserve, hidden, depth + 1);
  }
  if (cell && next(node)) {
    rendered_run(out, '\t');
  }
  if (out->breaks < breaks) {
    out->breaks = breaks;
  }
}

static ZxValue inner_text(ZxRuntime *r, Node *node) {
  if (tree_root(node)->html.type != HTML_DOCUMENT) {
    return text_content(r, node);
  }
  for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    char css[512];
    author_style(r, p, NULL, "display", css);
    if (!strcasecmp(*css ? css : default_display(p), "none")) {
      return text_content(r, node);
    }
  }
  RenderedText out = {0};
  render_text(r, node, &out, 0, 0, 0);
  ZxValue text = zx_utf8_bytes(r, out.bytes ? out.bytes : "", out.length);
  free(out.bytes);
  return text;
}

static void set_inner_text(ZxRuntime *r, Node *node, ZxValue value) {
  ZxValue text = value.type == ZX_NULL ? zx_utf8(r, "") : zx_text(r, value);
  Node *fragment = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
  const uint16_t *units = text.heap->text;
  size_t start = 0;
  for (size_t i = 0; i <= text.heap->length; i++) {
    if (i != text.heap->length && units[i] != '\r' && units[i] != '\n') {
      continue;
    }
    if (i > start) {
      append(r, fragment, text_node(r, zx_string(r, units + start, i - start)));
    }
    if (i < text.heap->length) {
      append(r, fragment, create_element(r, zx_utf8(r, "br")));
      if (units[i] == '\r' && i + 1 < text.heap->length && units[i + 1] == '\n') {
        i++;
      }
    }
    start = i + 1;
  }
  ZxRoots roots = {r->roots, &fragment->self, 1};
  r->roots = &roots;
  replace_content(r, node, zx_utf8(r, ""), 0);
  append(r, node, fragment);
  r->roots = roots.parent;
}
