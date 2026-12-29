/* The microdata of dragged elements as JSON, in the form that HTML gives it. */
typedef struct MicroItem {
  const struct MicroItem *outer;
  Node *node;
} MicroItem;

typedef struct {
  Node *node;
  const char *name;
  size_t length;
} MicroProperty;

typedef struct {
  MicroProperty *items;
  size_t count, room;
} MicroProperties;

static const char *next_token(const char *text, size_t *length) {
  static const char spaces[] = " \t\n\f\r";
  text += strspn(text, spaces);
  *length = strcspn(text, spaces);
  return *length ? text : NULL;
}

static void json_bytes(FILE *out, const char *text, size_t length) {
  fputc('"', out);
  for (size_t i = 0; i < length; i++) {
    unsigned char c = (unsigned char)text[i];
    if (c < 32) {
      fprintf(out, "\\u%04x", c);
    } else {
      if (c == '"' || c == '\\') {
        fputc('\\', out);
      }
      fputc(c, out);
    }
  }
  fputc('"', out);
}

static void json_value(ZxRuntime *r, FILE *out, ZxValue value) {
  char *text = zx_to_utf8(r, value);
  json_bytes(out, text, strlen(text));
  free(text);
}

static void add_properties(MicroProperties *found, Node *item, Node *from,
                           unsigned depth) {
  if (from == item || depth > 256) {
    return;
  }
  const char *names = attribute(from, "itemprop");
  for (size_t i = 0; i < found->count; i++) {
    if (found->items[i].node == from) {
      return;
    }
  }
  size_t length;
  for (const char *at = names; at && (at = next_token(at, &length)); at += length) {
    if (found->count == found->room) {
      found->room = found->room ? found->room * 2 : 8;
      found->items = realloc(found->items, found->room * sizeof *found->items);
      if (!found->items) {
        zx_error("out of memory");
      }
    }
    found->items[found->count++] = (MicroProperty){from, at, length};
  }
  for (Node *n = attribute(from, "itemscope") ? NULL : first(from); n; n = next(n)) {
    if (n->html.type == HTML_ELEMENT) {
      add_properties(found, item, n, depth + 1);
    }
  }
}

static int property_order(const void *left, const void *right) {
  const MicroProperty *a = left, *b = right;
  if (a->node == b->node) {
    return a->name < b->name ? -1 : a->name > b->name;
  }
  return compare_points((Boundary){a->node, 0}, (Boundary){b->node, 0});
}

static ZxValue micro_value(ZxRuntime *r, Node *node) {
  const char *plain = element_in(node, "meta")         ? "content"
                      : element_in(node, "data meter") ? "value"
                                                       : NULL,
             *link = element_in(node, "audio embed iframe img source track video")
                         ? "src"
                     : element_in(node, "a area link") ? "href"
                     : element_in(node, "object")      ? "data"
                                                       : NULL;
  if (plain || link) {
    const char *text = attribute(node, plain ? plain : link);
    ZxValue value = zx_utf8(r, text ? text : "");
    if (link && text) {
      value = try_url(r, value, document_base(r, tree_root(node)));
    }
    return value.type == ZX_STRING ? value : zx_utf8(r, "");
  }
  if (element_in(node, "time") && attribute(node, "datetime")) {
    return zx_utf8(r, attribute(node, "datetime"));
  }
  return text_content(r, node);
}

static void micro_item(ZxRuntime *r, FILE *out, Node *node, const MicroItem *outer) {
  MicroItem item = {outer, node};
  MicroProperties found = {0};
  size_t length;
  const char *types = attribute(node, "itemtype"), *id = attribute(node, "itemid"),
             *refs = attribute(node, "itemref");
  fputc('{', out);
  if (types && next_token(types, &length)) {
    fputs("\"type\":[", out);
    const char *comma = "";
    for (const char *at = types; (at = next_token(at, &length)); at += length) {
      fputs(comma, out);
      json_bytes(out, at, length);
      comma = ",";
    }
    fputs("],", out);
  }
  if (id) {
    ZxValue url = try_url(r, zx_utf8(r, id), document_base(r, tree_root(node)));
    fputs("\"id\":", out);
    json_value(r, out, url.type == ZX_STRING ? url : zx_utf8(r, id));
    fputc(',', out);
  }
  for (Node *n = first(node); n; n = next(n)) {
    if (n->html.type == HTML_ELEMENT) {
      add_properties(&found, node, n, 0);
    }
  }
  Node *root = tree_root(node);
  for (const char *at = refs; at && (at = next_token(at, &length)); at += length) {
    for (Node *n = first(root); n; n = following(root, n)) {
      const char *name = n->html.type == HTML_ELEMENT ? attribute(n, "id") : NULL;
      if (name && strlen(name) == length && !strncmp(name, at, length)) {
        add_properties(&found, node, n, 0);
        break;
      }
    }
  }
  if (found.count) {
    qsort(found.items, found.count, sizeof *found.items, property_order);
  }
  fputs("\"properties\":{", out);
  const char *comma = "";
  for (size_t i = 0; i < found.count; i++) {
    MicroProperty *p = &found.items[i];
    int first_use = 1;
    const char *between = "";
    for (size_t j = 0; j < found.count; j++) {
      MicroProperty *q = &found.items[j];
      if (q->length != p->length || strncmp(q->name, p->name, p->length)) {
        continue;
      }
      if (j < i) {
        first_use = 0;
        break;
      }
      if (j == i) {
        fputs(comma, out);
        json_bytes(out, p->name, p->length);
        fputs(":[", out);
      }
      fputs(between, out);
      between = ",";
      if (attribute(q->node, "itemscope")) {
        const MicroItem *seen = &item;
        while (seen && seen->node != q->node) {
          seen = seen->outer;
        }
        if (seen) {
          fputs("\"ERROR\"", out);
        } else {
          micro_item(r, out, q->node, &item);
        }
      } else {
        json_value(r, out, micro_value(r, q->node));
      }
    }
    if (first_use) {
      fputc(']', out);
      comma = ",";
    }
  }
  fputs("}}", out);
  free(found.items);
}

static int micro_top(Node *node) {
  return node->html.type == HTML_ELEMENT && attribute(node, "itemscope") &&
         !attribute(node, "itemprop");
}
