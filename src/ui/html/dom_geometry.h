/* What a program learns of the places of elements, and scrolling. */

typedef struct {
  double x, y, width, height;
} ClientBox;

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

/* Moves the corners of a box as `transform` of NODE and of those around it says. */
static void transform_box(ZxRuntime *r, Node *node, ClientBox *at) {
  double x[4] = {at->x, at->x + at->width, at->x, at->x + at->width},
         y[4] = {at->y, at->y, at->y + at->height, at->y + at->height};
  int moved = 0;
  for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    char value[CSS_VALUE], origin[CSS_VALUE], *next;
    const LayoutBox *box = box_of(p);
    if (!box || box->inline_level || style_is(r, p, "transform", "none")) {
      continue;
    }
    computed_text(r, p, NULL, "transform", value);
    computed_text(r, p, NULL, "transform-origin", origin);
    double m[6], ox = box->x + ascii_strtod(origin, &next),
                 oy = box->y + ascii_strtod(*next ? next + 2 : next, NULL);
    const char *text = value + 7;
    if (strncmp(value, "matrix(", 7)) {
      continue;
    }
    for (int i = 0; i < 6; i++) {
      m[i] = ascii_strtod(text, &next);
      text = next + (*next == ',');
    }
    for (int i = 0; i < 4; i++) {
      double dx = x[i] - ox, dy = y[i] - oy;
      x[i] = m[0] * dx + m[2] * dy + m[4] + ox;
      y[i] = m[1] * dx + m[3] * dy + m[5] + oy;
    }
    moved = 1;
  }
  if (moved) {
    at->x = fmin(fmin(x[0], x[1]), fmin(x[2], x[3]));
    at->y = fmin(fmin(y[0], y[1]), fmin(y[2], y[3]));
    at->width = fmax(fmax(x[0], x[1]), fmax(x[2], x[3])) - at->x;
    at->height = fmax(fmax(y[0], y[1]), fmax(y[2], y[3])) - at->y;
  }
}

/* The elements at a place of the document, the topmost first, or only that one. */
static ZxValue hit_elements(ZxRuntime *r, Node *document, double x, double y, int all) {
  ZxValue found = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &found, 1};
  r->roots = &roots;
  layout(r, document);
  int level = INT_MAX;
  for (;;) {
    int below = INT_MIN;
    for (size_t i = 0; i < page.box_count; i++) {
      if (page.boxes[i].level < level && page.boxes[i].level > below) {
        below = page.boxes[i].level;
      }
    }
    level = below;
    for (size_t i = page.box_count; level > INT_MIN && i--;) {
      Node *node = page.boxes[i].node;
      if (node->html.type == HTML_TEXT || page.boxes[i].level != level ||
          outside_modal(node)) {
        continue;
      }
      ClientBox place = {page.boxes[i].x, page.boxes[i].y, page.boxes[i].width,
                         page.boxes[i].height},
                *box = &place;
      transform_box(r, node, box);
      int root = element_in(node, "html"); /* It has all that is left of the window. */
      if ((!root && (x < box->x || y < box->y || x >= box->x + box->width ||
                     y >= box->y + box->height)) ||
          style_is(r, node, "pointer-events", "none") ||
          !style_is(r, node, "visibility", "visible")) {
        continue;
      }
      if (element_in(node, "img object")) {
        node = image_map_target(node, x - box->x, y - box->y);
      }
      push(r, found, node->self);
      if (!all) {
        level = INT_MIN;
      }
    }
    if (level == INT_MIN) {
      break;
    }
  }
  r->roots = roots.parent;
  return found;
}

/* How far down the contents of a document reach. */
static double document_height(ZxRuntime *r, Node *document) {
  double height = 0;
  page_open();
  layout(r, document);
  for (size_t i = 0; i < page.box_count; i++) {
    const LayoutBox *box = &page.boxes[i];
    if (box->node->html.type != HTML_TEXT &&
        !style_is(r, box->node, "position", "fixed")) {
      double after = element_in(box->node, "body") ? fmax(0, box->after) : 0;
      height = fmax(height, box->y + box->height + after);
    }
  }
  page_close();
  return ceil(height - 0.01);
}

static double finite_number(ZxRuntime *r, ZxValue value) {
  double number = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1).number;
  return isfinite(number) ? number : 0;
}

/* Hit testing requires finite WebIDL coordinates. Scrolling has separate
 * normalization rules for non-finite values. */
static double hit_coordinate(ZxRuntime *r, ZxValue value, const char *method,
                             int single) {
  double n = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1).number;
  if (single) {
    n = (float)n;
  }
  if (!isfinite(n)) {
    failed(r, "TypeError", "Document", method,
           single ? "The provided float value is non-finite."
                  : "The provided double value is non-finite.");
  }
  return n;
}

#include "dom_rect.h"

static ZxValue client_rect(ZxRuntime *r, ClientBox box) {
  ZxValue values[] = {zx_number(box.x), zx_number(box.y), zx_number(box.width),
                      zx_number(box.height)};
  return make_rect(r, active_document(r), 1, values);
}

enum { RANGE_RECTS, RANGE_BOUNDS, CARET_RECT };

typedef struct {
  ZxValue rects;
  ClientBox bounds;
  int any, area, mode;
} ClientRects;

static void add_rect(ZxRuntime *r, ClientRects *result, Node *node, ClientBox part) {
  transform_box(r, node, &part);
  part.y -= page.laid_out->scroll_y;
  if (result->mode == RANGE_RECTS) {
    push(r, result->rects, client_rect(r, part));
    return;
  }
  ClientBox *bounds = &result->bounds;
  if (!result->any || (!result->area && part.width && part.height)) {
    *bounds = part;
  } else if (part.width && part.height) {
    double right = fmax(bounds->x + bounds->width, part.x + part.width),
           bottom = fmax(bounds->y + bounds->height, part.y + part.height);
    bounds->x = fmin(bounds->x, part.x);
    bounds->y = fmin(bounds->y, part.y);
    bounds->width = right - bounds->x;
    bounds->height = bottom - bounds->y;
  }
  result->area |= part.width && part.height;
  result->any = 1;
}

static ZxValue finish_rects(ZxRuntime *r, ClientRects *result) {
  if (result->mode == RANGE_RECTS) {
    return list_new(r, RECT_LIST, NULL, FOUND, zx_void(), zx_void(), result->rects);
  }
  return result->mode == CARET_RECT && !result->any ? zx_null()
                                                    : client_rect(r, result->bounds);
}

/* Wrapped inline boxes share the line's baseline. Combine adjacent descendants
 * on that line after alignment, before applying ancestor transforms. */
static void element_fragments(ZxRuntime *r, ClientRects *result, const LayoutBox *box) {
  Node *node = box->node;
  int found = 0;
  ClientBox part = {0};
  if (box->inline_level && box->line == LINE_NONE) {
    double baseline = 0;
    for (size_t i = node->box_slot + 1; i < box->last; i++) {
      const LayoutBox *child = &page.boxes[i];
      if (!child->stop_end && child->line != LINE_BASE &&
          !element_in(child->node, "br")) {
        continue;
      }
      double y = child->y + child->above;
      if (!found || fabs(y - baseline) > 0.01) {
        if (found) {
          add_rect(r, result, node, part);
        }
        baseline = y;
        double left = found ? 0 : box->padding[LEFT] + box->border[LEFT];
        part = (ClientBox){child->x - left, y - box->above, child->width + left,
                           box->above + box->padding[BOTTOM] + box->border[BOTTOM] +
                               round(font_size_of(r, node, NULL) * 0.216)};
        found = 1;
      } else {
        double right = fmax(part.x + part.width, child->x + child->width);
        part.x = fmin(part.x, child->x);
        part.width = right - part.x;
      }
      if (child->line == LINE_BASE && child->last > i) {
        i = child->last - 1;
      }
    }
  }
  if (found) {
    part.width += box->padding[RIGHT] + box->border[RIGHT];
  } else {
    part = (ClientBox){box->x, box->y, box->width, box->height};
  }
  add_rect(r, result, node, part);
}

static ZxValue element_rect(ZxRuntime *r, Node *node, int bounding) {
  ClientRects result = {.mode = bounding ? RANGE_BOUNDS : RANGE_RECTS,
                        .rects = zx_array(r, NULL, 0)};
  ZxRoots roots = {r->roots, &result.rects, 1};
  r->roots = &roots;
  page_open();
  const LayoutBox *found = layout(r, node);
  if (found) {
    element_fragments(r, &result, found);
  }
  page_close();
  ZxValue value = finish_rects(r, &result);
  r->roots = roots.parent;
  return value;
}

static ZxValue geometry_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  Node *node = unwrap(fn.heap->items[0]), *doc = tree_root(node);
  if (node->html.type == HTML_DOCUMENT) {
    int all = zx_truth(fn.heap->items[1]);
    const char *name = all ? "elementsFromPoint" : "elementFromPoint";
    need_arguments(r, "Document", name, count, 2);
    double x = hit_coordinate(r, args[0], name, 0);
    double y = hit_coordinate(r, args[1], name, 0);
    page_open();
    ZxValue found =
        x < 0 || y < 0 || x >= viewport_size(r, doc, 1) || y >= viewport_size(r, doc, 0)
            ? zx_array(r, NULL, 0)
            : hit_elements(r, doc, x, y + doc->scroll_y, all);
    page_close();
    return all ? found : found.heap->length ? found.heap->items[0] : zx_null();
  }
  return element_rect(r, node, 1);
}

/* Whether a program can scroll the contents of NODE. */
static int scrolls(ZxRuntime *r, Node *node) {
  return !style_is(r, node, "overflow-y", "visible clip") ||
         !style_is(r, node, "overflow-x", "visible clip");
}

/* The element that offsetLeft and offsetTop count from. */
static Node *offset_parent(ZxRuntime *r, Node *node) {
  if (element_in(node, "html body") || !layout(r, node) ||
      style_is(r, node, "position", "fixed")) {
    return NULL;
  }
  int placed = box_of(node)->positioned;
  for (Node *p = parent(node); p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    const LayoutBox *box = box_of(p);
    if ((box && box->positioned) || element_in(p, "body") ||
        (!placed && element_in(p, "td th table"))) {
      return p;
    }
  }
  return NULL;
}

static double offset_of(ZxRuntime *r, Node *node, int horizontal) {
  const LayoutBox *box = box_of(node);
  Node *outer = offset_parent(r, node);
  const LayoutBox *from = outer ? box_of(outer) : NULL;
  if (!box || element_in(node, "body")) {
    return 0;
  }
  double at = horizontal ? box->x : box->y;
  if (from && (from->positioned || !element_in(outer, "body"))) {
    at -= horizontal ? from->x + from->border[LEFT] : from->y + from->border[TOP];
  } else if (!outer && style_is(r, node, "position", "fixed")) {
    at -= horizontal ? 0 : tree_root(node)->scroll_y;
  }
  for (Node *p = parent(node); p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    at += horizontal ? p->scroll_x : p->scroll_y;
    if (p == outer) {
      break;
    }
  }
  return round(at);
}

/* The size of all that NODE holds. */
static double scroll_size(ZxRuntime *r, Node *node, int horizontal) {
  if (element_in(node, "html")) {
    double window = viewport_size(r, tree_root(node), horizontal);
    if (horizontal) {
      return window;
    }
    double height = 0;
    for (size_t i = 0; i < page.box_count; i++) {
      height = fmax(height, page.boxes[i].y + page.boxes[i].height);
    }
    return fmax(window, round(height));
  }
  const LayoutBox *box = box_of(node);
  double inner = horizontal ? box->width - box->border[LEFT] - box->border[RIGHT]
                            : box->height - box->border[TOP] - box->border[BOTTOM];
  return round(fmax(inner, horizontal ? box->right - box->x - box->border[LEFT]
                                      : box->bottom - box->y - box->border[TOP]));
}

static double client_size(ZxRuntime *r, Node *node, int horizontal) {
  if (element_in(node, "html")) {
    return viewport_size(r, tree_root(node), horizontal);
  }
  const LayoutBox *box = box_of(node);
  if (!box || box->inline_level) {
    return 0;
  }
  return round(horizontal ? box->width - box->border[LEFT] - box->border[RIGHT]
                          : box->height - box->border[TOP] - box->border[BOTTOM]);
}

/* offsetWidth and the others, or nothing for another name. */
static ZxValue read_place(ZxRuntime *r, Node *node, const char *name) {
  if (!token_in(
          "clientWidth clientHeight clientTop clientLeft offsetWidth offsetHeight "
          "offsetTop offsetLeft offsetParent scrollWidth scrollHeight scrollTop "
          "scrollLeft",
          name)) {
    return zx_void();
  }
  int horizontal = strstr(name, "Width") || strstr(name, "Left");
  page_open();
  const LayoutBox *box = layout(r, node);
  double value = 0;
  ZxValue result = zx_void();
  if (!strcmp(name, "offsetParent")) {
    result = handle(offset_parent(r, node));
  } else if (!strncmp(name, "scroll", 6) &&
             (strstr(name, "Top") || strstr(name, "Left"))) {
    value = !box                       ? 0
            : element_in(node, "html") ? (horizontal ? 0 : tree_root(node)->scroll_y)
            : horizontal               ? node->scroll_x
                                       : node->scroll_y;
  } else if (!box) {
    value = 0;
  } else if (token_in("clientTop clientLeft", name)) {
    value = box->inline_level ? 0 : box->border[horizontal ? LEFT : TOP];
  } else if (!strncmp(name, "client", 6)) {
    value = client_size(r, node, horizontal);
  } else if (!strncmp(name, "scroll", 6)) {
    value = box->inline_level ? 0 : scroll_size(r, node, horizontal);
  } else if (token_in("offsetWidth offsetHeight", name)) {
    value = round(horizontal ? box->width : box->height);
  } else {
    value = offset_of(r, node, horizontal);
  }
  page_close();
  return result.type == ZX_VOID ? zx_number(value) : result;
}

static ZxValue scroll_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  node->scroll_pending = 0;
  fire_event(r, node, "onscroll", 0, 0);
  return zx_void();
}

/* Tells the program with the next picture that NODE has been scrolled. */
static void scrolled(ZxRuntime *r, Node *node) {
  if (!node->scroll_pending) {
    node->scroll_pending = 1;
    Node *doc = tree_root(node);
    ZxValue document =
        doc->html.type == HTML_DOCUMENT ? doc->self : host_state(r).heap->items[0];
    document_task(r, document, zx_native_closure(r, scroll_event, &node->self, 1),
                  zx_array(r, NULL, 0), 1000.0 / 60, 0, 1);
  }
}

/* Shows the page from TOP on, as far as it goes. */
static void scroll_page(ZxRuntime *r, Node *doc, double top) {
  double end = document_height(r, doc) - viewport_size(r, doc, 0),
         y = fmin(fmax(0, end), fmax(0, top));
  if (y != doc->scroll_y) {
    doc->scroll_y = y;
    scrolled(r, doc);
  }
}

/* Scrolls the contents of NODE to X and Y; NAN leaves one as it is. */
static void scroll_element(ZxRuntime *r, Node *node, double x, double y) {
  if (element_in(node, "html")) {
    if (isfinite(y)) {
      scroll_page(r, tree_root(node), y);
    }
    return;
  }
  page_open();
  double to_x = node->scroll_x, to_y = node->scroll_y;
  if (layout(r, node) && scrolls(r, node)) {
    double wide = scroll_size(r, node, 1) - client_size(r, node, 1),
           high = scroll_size(r, node, 0) - client_size(r, node, 0);
    to_x = isfinite(x) ? fmin(fmax(0, wide), fmax(0, x)) : to_x;
    to_y = isfinite(y) ? fmin(fmax(0, high), fmax(0, y)) : to_y;
  }
  page_close();
  if (to_x != node->scroll_x || to_y != node->scroll_y) {
    node->scroll_x = to_x;
    node->scroll_y = to_y;
    scrolled(r, node);
  }
}

/* The places that `scrollTo(x, y)` or `scrollTo({ left, top })` names. */
static void scroll_places(ZxRuntime *r, const char *type, const char *name,
                          const ZxValue *args, size_t count, double *x, double *y) {
  *x = *y = NAN;
  if (count == 1 && args[0].type != ZX_VOID && args[0].type != ZX_NULL) {
    if (args[0].type != ZX_OBJECT) {
      failed(r, "TypeError", type, name,
             "The provided value is not of type 'ScrollToOptions'.");
    }
    ZxValue left = field(r, args[0], "left"), top = field(r, args[0], "top");
    *x = left.type == ZX_VOID ? NAN : finite_number(r, left);
    *y = top.type == ZX_VOID ? NAN : finite_number(r, top);
  } else if (count > 1) {
    *x = finite_number(r, args[0]);
    *y = finite_number(r, args[1]);
  }
}

/* Where an element of SIZE at AT goes in a window of ROOM: at its start or end, in its
 * middle, or as near as it takes to be seen. */
static double scroll_goal(const char *where, double at, double size, double room) {
  if (!strcmp(where, "end")) {
    return at + size - room;
  }
  if (!strcmp(where, "center")) {
    return at + (size - room) / 2;
  }
  if (!strcmp(where, "nearest")) {
    int before = at<0, after = at + size> room;
    return before == after ? 0 : (size <= room) == before ? at : at + size - room;
  }
  return at;
}

static void scroll_into_view(ZxRuntime *r, Node *node, const ZxValue *args,
                             size_t count) {
  char block[64] = "start", across[64] = "nearest";
  if (count && args[0].type == ZX_OBJECT) {
    ZxValue value = field(r, args[0], "block");
    if (value.type == ZX_STRING) {
      member_name(value, block);
    }
    value = field(r, args[0], "inline");
    if (value.type == ZX_STRING) {
      member_name(value, across);
    }
  } else if (count && args[0].type != ZX_VOID && !zx_truth(args[0])) {
    strcpy(block, "end");
  }
  Node *doc = tree_root(node);
  for (Node *p = parent(node); p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    if (element_in(p, "html body")) {
      continue;
    }
    page_open();
    const LayoutBox *box = layout(r, node), *outer = box ? box_of(p) : NULL;
    double x = NAN, y = NAN;
    if (outer && scrolls(r, p)) {
      x = p->scroll_x + scroll_goal(across, box->x - outer->x - outer->border[LEFT],
                                    box->width, client_size(r, p, 1));
      y = p->scroll_y + scroll_goal(block, box->y - outer->y - outer->border[TOP],
                                    box->height, client_size(r, p, 0));
    }
    page_close();
    if (isfinite(y)) {
      scroll_element(r, p, x, y);
    }
  }
  page_open();
  const LayoutBox *box = layout(r, node);
  double y = !box ? NAN
                  : doc->scroll_y + scroll_goal(block, box->y - doc->scroll_y,
                                                box->height, viewport_size(r, doc, 0));
  page_close();
  if (isfinite(y)) {
    scroll_page(r, doc, y);
  }
}

static int element_visible(ZxRuntime *r, Node *node, ZxValue options) {
  int opacity = 0, visibility = 0;
  if (options.type == ZX_OBJECT) {
    opacity = zx_truth(field(r, options, "opacityProperty")) ||
              zx_truth(field(r, options, "checkOpacity"));
    visibility = zx_truth(field(r, options, "visibilityProperty")) ||
                 zx_truth(field(r, options, "checkVisibilityCSS"));
  }
  page_open();
  int visible = layout(r, node) != NULL;
  if (visible && visibility) {
    visible = style_is(r, node, "visibility", "visible");
  }
  for (Node *p = node; visible && p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    char value[CSS_VALUE];
    style_value(r, p, "opacity", value);
    visible = !(opacity && ascii_strtod(value, NULL) == 0) &&
              !(p != node && style_is(r, p, "content-visibility", "hidden"));
  }
  page_close();
  return visible;
}

/* The methods of an element that need its place. Returns 0 for any other. */
static int call_place(ZxRuntime *r, Node *node, const char *name, const ZxValue *args,
                      size_t count, ZxValue *result) {
  *result = zx_void();
  if (node->html.type != HTML_ELEMENT) {
    return 0;
  }
  if (!strcmp(name, "getClientRects")) {
    *result = element_rect(r, node, 0);
  } else if (token_in("scroll scrollTo scrollBy", name)) {
    double x, y;
    scroll_places(r, "Element", name, args, count, &x, &y);
    if (!strcmp(name, "scrollBy")) {
      x += node->scroll_x;
      y += element_in(node, "html") ? tree_root(node)->scroll_y : node->scroll_y;
    }
    scroll_element(r, node, x, y);
  } else if (token_in("scrollIntoView scrollIntoViewIfNeeded", name)) {
    scroll_into_view(r, node, args, count);
  } else if (!strcmp(name, "checkVisibility")) {
    *result = zx_boolean(element_visible(r, node, count ? args[0] : zx_void()));
  } else if (token_in("setPointerCapture releasePointerCapture", name)) {
    need_arguments(r, "Element", name, count, 1);
    if (finite_number(r, args[0]) != 1) { /* The mouse is always there. */
      failed(r, "NotFoundError", "Element", name,
             "No active pointer with the given id is found.");
    }
  } else if (!strcmp(name, "hasPointerCapture")) {
    need_arguments(r, "Element", name, count, 1);
    *result = zx_boolean(0);
  } else {
    return 0;
  }
  return 1;
}

static void scroll_fragment(ZxRuntime *r, Node *doc) {
  char *hash = zx_to_utf8(r, url_part(r, doc->address, "hash"));
  char *name = hash + (*hash == '#');
  decode_percent(name);
  Node *target = NULL;
  for (Node *n = first(doc); *name && n; n = following(doc, n)) {
    if (has_id(n, name)) {
      target = n;
      break;
    }
    if (!target && element_in(n, "a") && attribute(n, "name") &&
        !strcmp(name, attribute(n, "name"))) {
      target = n;
    }
  }
  if (target) {
    page_open();
    const LayoutBox *box = layout(r, target);
    double y = box ? box->y : 0;
    page_close();
    doc->scroll_y =
        fmin(fmax(0, document_height(r, doc) - viewport_size(r, doc, 0)), fmax(0, y));
  } else if (!*name || !strcasecmp(name, "top")) {
    doc->scroll_y = 0;
  }
  free(hash);
}

/* Where the inside of the border of NODE starts in the window. */
static void element_place(ZxRuntime *r, Node *node, double *x, double *y) {
  page_open();
  const LayoutBox *found = layout(r, node);
  if (found) {
    ClientBox box = {found->x + found->border[LEFT], found->y + found->border[TOP], 0,
                     0};
    transform_box(r, node, &box);
    *x = box.x;
    *y = box.y - tree_root(node)->scroll_y;
  }
  page_close();
}
