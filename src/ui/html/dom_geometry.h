/* Geometry for display-independent documents. Use the same author cascade,
 * viewport and replaced-element sizes as getComputedStyle. */
typedef struct {
  double x, y, width, height;
} ClientBox;

typedef struct {
  Node *target, *hit;
  ClientBox bounds;
  double x, y;
} GeometryQuery;

static int area_hit(Node *area, double x, double y) {
  const char *shape = attribute(area, "shape"), *coords = attribute(area, "coords");
  if (shape && !strcasecmp(shape, "default")) {
    return 1;
  }
  if (!coords) {
    return 0;
  }
  double *values = malloc((strlen(coords) + 1) * sizeof *values);
  if (!values) {
    zx_error("cannot allocate image map coordinates");
  }
  size_t count = 0;
  while (*coords) {
    coords += strspn(coords, ", \n\r\f\t");
    char *end;
    double value = ascii_strtod(coords, &end);
    if (end == coords || !isfinite(value)) {
      break;
    }
    values[count++] = value;
    coords = end;
  }
  int inside = 0;
  if (shape && (!strcasecmp(shape, "circle") || !strcasecmp(shape, "circ"))) {
    inside = count >= 3 && values[2] >= 0 &&
             hypot(x - values[0], y - values[1]) <= values[2];
  } else if (shape && (!strcasecmp(shape, "poly") || !strcasecmp(shape, "polygon"))) {
    count -= count % 2;
    if (count >= 6) {
      for (size_t i = 0, j = count - 2; i < count; j = i, i += 2) {
        double x1 = values[j], y1 = values[j + 1], x2 = values[i], y2 = values[i + 1];
        if ((y1 > y) != (y2 > y) && x < x1 + (x2 - x1) * (y - y1) / (y2 - y1)) {
          inside = !inside;
        }
      }
    }
  } else if (count >= 4) {
    inside = x >= fmin(values[0], values[2]) && x <= fmax(values[0], values[2]) &&
             y >= fmin(values[1], values[3]) && y <= fmax(values[1], values[3]);
  }
  free(values);
  return inside;
}

static Node *image_map_target(Node *image, double x, double y) {
  const char *use = attribute(image, "usemap");
  if (!use || *use != '#' || !use[1]) {
    return image;
  }
  Node *root = tree_root(image);
  for (Node *map = first(root); map; map = following(root, map)) {
    if (!element_in(map, "map")) {
      continue;
    }
    const char *name = attribute(map, "name");
    if (!name || strcmp(name, use + 1)) {
      continue;
    }
    for (Node *area = first(map); area; area = following(map, area)) {
      if (element_in(area, "area") && area_hit(area, x, y)) {
        return area;
      }
    }
    break;
  }
  return image;
}

static ClientBox measure_box(ZxRuntime *r, Node *node, double x, double y, double width,
                             GeometryQuery *query, unsigned depth) {
  ClientBox box = {x, y, 0, 0};
  if (depth > 256) {
    zx_error("geometry nesting limit exceeded");
  }
  if (node->html.type == HTML_TEXT) {
    ZxValue text = collapsed_text(r, node);
    box.width = text.heap->length * 8;
    box.height = box.width > 0 ? 16 : 0;
    return box;
  }
  if (node->html.type != HTML_ELEMENT) {
    return box;
  }
  char css[512];
  author_style(r, node, NULL, "display", css);
  const char *display = *css ? css : default_display(node);
  if (!strcmp(display, "none")) {
    return box;
  }
  int block = token_in("block table flex grid list-item flow-root", display);
  box.width = element_size(r, node, 1, 0);
  box.height = element_size(r, node, 0, 0);
  if (block && !box.width) {
    box.width = width;
  }
  double available = box.width > 0 ? box.width : width;
  if (element_in(node, "body")) {
    author_style(r, node, NULL, "margin", css);
    double margin = *css ? ascii_strtod(css, NULL) : 8;
    if (isfinite(margin)) {
      box.x += margin;
      box.y += margin;
      available = box.width = fmax(0, available - 2 * margin);
    }
  }
  Node *prior = query->hit;
  double line = 0, offset = 0, run = 0, widest = 0;
  for (Node *child = first(node); child; child = next(child)) {
    int new_line = 0;
    if (child->html.type == HTML_ELEMENT) {
      author_style(r, child, NULL, "display", css);
      const char *style = *css ? css : default_display(child);
      if (!strcmp(style, "none")) {
        continue;
      }
      new_line = token_in("block table flex grid flow-root list-item", style);
    }
    if (new_line || element_in(child, "br")) {
      offset += element_in(child, "br") ? fmax(16, line) : line;
      run = line = 0;
    }
    ClientBox child_box =
        measure_box(r, child, box.x + run, box.y + offset, available, query, depth + 1);
    widest = fmax(widest, run + child_box.width);
    if (new_line) {
      offset = child_box.y - box.y + child_box.height;
    } else {
      run += child_box.width;
      line = fmax(line, child_box.height);
    }
  }
  if (!box.width && !block) {
    box.width = widest;
  }
  if (!box.height || element_in(node, "html")) {
    box.height = fmax(box.height, offset + line);
  }
  if (node == query->target) {
    query->bounds = box;
  }
  if (!query->target && prior == query->hit && query->x >= box.x && query->y >= box.y &&
      query->x < box.x + box.width && query->y < box.y + box.height &&
      !outside_modal(node)) {
    author_style(r, node, NULL, "pointer-events", css);
    int pointer = strcmp(css, "none");
    author_style(r, node, NULL, "visibility", css);
    if (pointer && !token_in("hidden collapse", css)) {
      query->hit = element_in(node, "img object")
                       ? image_map_target(node, query->x - box.x, query->y - box.y)
                       : node;
    }
  }
  return box;
}

static double document_geometry(ZxRuntime *r, Node *doc, GeometryQuery *query) {
  double height = 0;
  for (Node *n = first(doc); n; n = next(n)) {
    if (n->html.type == HTML_ELEMENT) {
      ClientBox box = measure_box(r, n, 0, 0, viewport_size(r, doc, 1), query, 0);
      height = fmax(height, box.y + box.height);
    }
  }
  return height;
}

static ZxValue geometry_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  Node *node = unwrap(fn.heap->items[0]), *doc = tree_root(node);
  if (node->html.type == HTML_DOCUMENT) {
    if (count < 2) {
      dom_exception(r, "TypeError", "coordinates required");
    }
    double x = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), args, 1).number;
    double y = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), args + 1, 1).number;
    if (!isfinite(x) || !isfinite(y) || x < 0 || y < 0 ||
        x >= viewport_size(r, doc, 1) || y >= viewport_size(r, doc, 0)) {
      return zx_null();
    }
    GeometryQuery query = {.x = x, .y = y + doc->scroll_y};
    document_geometry(r, doc, &query);
    return handle(query.hit);
  }
  GeometryQuery query = {.target = node};
  if (doc->html.type == HTML_DOCUMENT) {
    document_geometry(r, doc, &query);
  }
  ClientBox box = query.bounds;
  if (box.width || box.height) {
    box.y -= doc->scroll_y;
  }
  ZxValue rect = zx_object(r, NULL, NULL, 0);
  put(r, rect, "x", zx_number(box.x));
  put(r, rect, "y", zx_number(box.y));
  put(r, rect, "left", zx_number(box.x));
  put(r, rect, "top", zx_number(box.y));
  put(r, rect, "width", zx_number(box.width));
  put(r, rect, "height", zx_number(box.height));
  put(r, rect, "right", zx_number(box.x + box.width));
  put(r, rect, "bottom", zx_number(box.y + box.height));
  return rect;
}

static size_t decode_percent(char *);

static void scroll_fragment(ZxRuntime *r, Node *doc) {
  char *hash = zx_to_utf8(r, url_part(r, doc->address, "hash"));
  char *name = hash + (*hash == '#');
  decode_percent(name);
  Node *target = NULL;
  for (Node *n = first(doc); *name && n; n = following(doc, n)) {
    if (matches(n, name, 1)) {
      target = n;
      break;
    }
    if (!target && element_in(n, "a") && attribute(n, "name") &&
        !strcmp(name, attribute(n, "name"))) {
      target = n;
    }
  }
  if (target) {
    GeometryQuery query = {.target = target};
    double max_scroll =
        fmax(0, document_geometry(r, doc, &query) - viewport_size(r, doc, 0));
    doc->scroll_y = fmin(max_scroll, fmax(0, query.bounds.y));
  } else if (!*name || !strcasecmp(name, "top")) {
    doc->scroll_y = 0;
  }
  free(hash);
}
