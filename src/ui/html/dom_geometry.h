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
  for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = shown_parent(p)) {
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
  if (node->html.type == HTML_DOCUMENT || node->shadow_host.type == ZX_USERDATA) {
    int all = zx_truth(fn.heap->items[1]);
    const char *name = all ? "elementsFromPoint" : "elementFromPoint";
    need_arguments(r, "Document", name, count, 2);
    while (doc->shadow_host.type == ZX_USERDATA) {
      doc = tree_root(unwrap(doc->shadow_host));
    }
    if (doc->html.type != HTML_DOCUMENT) {
      return all ? zx_array(r, NULL, 0) : zx_null();
    }
    double x = hit_coordinate(r, args[0], name, 0);
    double y = hit_coordinate(r, args[1], name, 0);
    page_open();
    ZxValue found =
        x < 0 || y < 0 || x >= viewport_size(r, doc, 1) || y >= viewport_size(r, doc, 0)
            ? zx_array(r, NULL, 0)
            : hit_elements(r, doc, x, y + doc->scroll_y, 1);
    page_close();
    /* An element in a shadow tree is its host for those outside of it. */
    size_t kept = 0;
    for (size_t i = 0; i < found.heap->length; i++) {
      Node *hit = unwrap(found.heap->items[i]), *root;
      while ((root = tree_root(hit)) != node && root->shadow_host.type == ZX_USERDATA) {
        hit = unwrap(root->shadow_host);
      }
      if (root == node && (!kept || unwrap(found.heap->items[kept - 1]) != hit)) {
        found.heap->items[kept++] = hit->self;
      }
    }
    found.heap->length = kept;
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
  for (Node *p = shown_parent(node); p && p->html.type == HTML_ELEMENT;
       p = shown_parent(p)) {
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
    at -= horizontal ? 0 : shown_root(node)->scroll_y;
  }
  for (Node *p = shown_parent(node); p && p->html.type == HTML_ELEMENT;
       p = shown_parent(p)) {
    at += horizontal ? p->scroll_x : p->scroll_y;
    if (p == outer) {
      break;
    }
  }
  return round(at);
}

/* The size of all that NODE holds. */
/* Where on the page the box starts that layerX and layerY count from. */
static void layer_place(ZxRuntime *r, Node *node, double *x, double *y) {
  page_open();
  if (layout(r, node)) {
    for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = shown_parent(p)) {
      const LayoutBox *box = box_of(p);
      if (box && box->positioned) {
        *x = box->x;
        *y = box->y;
        break;
      }
    }
  }
  page_close();
}

static double scroll_size(ZxRuntime *r, Node *node, int horizontal) {
  if (element_in(node, "html")) {
    double window = viewport_size(r, shown_root(node), horizontal);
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
    return viewport_size(r, shown_root(node), horizontal);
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
            : element_in(node, "html") ? (horizontal ? 0 : shown_root(node)->scroll_y)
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
    Node *doc = shown_root(node);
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
      scroll_page(r, shown_root(node), y);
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
    ZxValue behavior = field(r, args[0], "behavior");
    if (behavior.type != ZX_VOID) {
      char word[16];
      member_name(zx_text(r, behavior), word);
      if (!token_in("auto instant smooth", word)) {
        failed(r, "TypeError", type, name,
               "The provided value is not a valid enum value of type ScrollBehavior.");
      }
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
  Node *doc = shown_root(node);
  for (Node *p = shown_parent(node); p && p->html.type == HTML_ELEMENT;
       p = shown_parent(p)) {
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
    (void)field(r, options, "contentVisibilityAuto"); /* All contents are laid out. */
    visibility = zx_truth(field(r, options, "visibilityProperty")) ||
                 zx_truth(field(r, options, "checkVisibilityCSS"));
  }
  page_open();
  int visible = layout(r, node) != NULL;
  if (visible && visibility) {
    visible = style_is(r, node, "visibility", "visible");
  }
  for (Node *p = node; visible && p && p->html.type == HTML_ELEMENT;
       p = shown_parent(p)) {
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
      y += element_in(node, "html") ? shown_root(node)->scroll_y : node->scroll_y;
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
    ZxValue ancestors = zx_array(r, &target->self, 1);
    ZxRoots roots = {r->roots, &ancestors, 1};
    r->roots = &roots;
    for (Node *n = target; n && n != doc; n = parent(n)) {
      const char *hidden = attribute(n, "hidden");
      if (hidden && !strcasecmp(hidden, "until-found")) {
        push(r, ancestors, n->self);
      }
    }
    for (size_t i = 1; i < ancestors.heap->length; i++) {
      Node *n = unwrap(ancestors.heap->items[i]);
      const char *hidden = attribute(n, "hidden");
      if (tree_root(n) != doc || !hidden || strcasecmp(hidden, "until-found")) {
        break;
      }
      fire_event(r, n, "onbeforematch", 1, 0);
      hidden = attribute(n, "hidden");
      if (tree_root(n) != doc || !hidden || strcasecmp(hidden, "until-found")) {
        break;
      }
      write_attribute(r, n, "hidden", zx_void(), 1);
    }
    r->roots = roots.parent;
    if (tree_root(target) != doc) {
      free(hash);
      return;
    }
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
    *y = box.y - shown_root(node)->scroll_y;
  }
  page_close();
}

/* SVG detached values and live attribute wrappers. A base value writes back
 * through the ordinary attribute mutation path. Its animated view observes
 * the same text, with mutation disabled. */
enum {
  SV_LENGTH,
  SV_ANGLE,
  SV_RATIO,
  SV_NUMBER,
  SV_TRANSFORM,
  SV_UNITS,
  SV_LENGTH_LIST,
  SV_NUMBER_LIST,
  SV_TRANSFORM_LIST,
  SV_POINT_LIST,
  SV_STRING_LIST,
  SV_ANIM_LENGTH,
  SV_ANIM_ANGLE,
  SV_ANIM_RATIO,
  SV_ANIM_LENGTH_LIST,
  SV_ANIM_NUMBER_LIST,
  SV_ANIM_TRANSFORM_LIST,
  SV_ANIM_RECT,
  SV_ANIM_NUMBER,
  SV_ANIM_STRING,
  SV_ANIM_BOOL,
  SV_ANIM_INTEGER,
  SV_ANIM_ENUM,
  SV_COUNT
};

static const char *const svg_types[] = {"SVGLength",
                                        "SVGAngle",
                                        "SVGPreserveAspectRatio",
                                        "SVGNumber",
                                        "SVGTransform",
                                        "SVGUnitTypes",
                                        "SVGLengthList",
                                        "SVGNumberList",
                                        "SVGTransformList",
                                        "SVGPointList",
                                        "SVGStringList",
                                        "SVGAnimatedLength",
                                        "SVGAnimatedAngle",
                                        "SVGAnimatedPreserveAspectRatio",
                                        "SVGAnimatedLengthList",
                                        "SVGAnimatedNumberList",
                                        "SVGAnimatedTransformList",
                                        "SVGAnimatedRect",
                                        "SVGAnimatedNumber",
                                        "SVGAnimatedString",
                                        "SVGAnimatedBoolean",
                                        "SVGAnimatedInteger",
                                        "SVGAnimatedEnumeration"};

enum {
  SV_KIND,
  SV_UNIT,
  SV_VALUE,
  SV_OWNER,
  SV_ATTR,
  SV_LOCKED,
  SV_MATRIX,
  SV_LIST,
  SV_CX,
  SV_CY,
  SV_SLOTS
};

static const char *const svg_lengths[] = {NULL, "",   "%",  "em", "ex", "px",
                                          "cm", "mm", "in", "pt", "pc"};
static const char *const svg_angles[] = {NULL, "", "deg", "rad", "grad"};
static const char *const svg_alignments[] = {
    NULL,       "none",     "xMinYMin", "xMidYMin", "xMaxYMin", "xMinYMid",
    "xMidYMid", "xMaxYMid", "xMinYMax", "xMidYMax", "xMaxYMax"};

static int svg_type(const char *name) {
  for (int i = 0; i < SV_COUNT; i++) {
    if (!strcmp(svg_types[i], name)) {
      return i;
    }
  }
  return -1;
}

static double svg_float(ZxRuntime *r, ZxValue value) {
  float f = (float)webidl_number(r, value).number;
  if (!isfinite(f)) {
    dom_exception(r, "TypeError", "Expected a finite SVG value");
  }
  return f;
}

static ZxValue *svg_slots(ZxRuntime *r, ZxValue obj, int kind) {
  ZxValue *s = webidl_state(r, obj, HOST_SVG_KEY).heap->items;
  if (s[SV_KIND].number != kind) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return s;
}

static ZxValue svg_wrap(ZxRuntime *r, Node *doc, int kind, ZxValue state) {
  const char *name = svg_types[kind];
  ZxValue proto = node_prototype(r, doc, node_class_named(name));
  return webidl_instance(r, HOST_SVG_KEY, name, state, proto);
}

static void svg_list_read(ZxRuntime *, ZxValue);

static ZxValue svg_value(ZxRuntime *r, Node *doc, int kind, ZxValue owner, ZxValue attr,
                         int locked) {
  ZxValue slots[SV_SLOTS] = {zx_number(kind),
                             zx_number(kind == SV_RATIO ? 6 : 1),
                             zx_number(kind == SV_RATIO),
                             owner,
                             attr,
                             zx_boolean(locked),
                             zx_void()};
  ZxValue state = zx_array(r, slots, SV_SLOTS);
  ZxRoots roots = {r->roots, &state, 1};
  r->roots = &roots;
  if (kind == SV_TRANSFORM) {
    double m[16];
    geo_identity(m);
    ZxValue matrix = geo_make(r, doc, GEO_SVG_MATRIX, m, 1, NULL);
    state.heap->items[SV_MATRIX] = matrix;
    push(r, webidl_state(r, matrix, HOST_GEOMETRY_KEY), state);
  }
  if (kind == SV_ANIM_RECT) {
    double data[4] = {0};
    for (int i = 0; i < 2; i++) {
      ZxValue rect = geo_make(r, doc, GEO_SVG_RECT, data, 1, NULL);
      state.heap->items[i ? SV_VALUE : SV_UNIT] = rect;
      ZxValue g = webidl_state(r, rect, HOST_GEOMETRY_KEY);
      push(r, g, owner);
      push(r, g, zx_boolean(i));
    }
  }
  if (kind >= SV_ANIM_LENGTH && kind <= SV_ANIM_TRANSFORM_LIST) {
    int base = kind >= SV_ANIM_LENGTH_LIST ? SV_LENGTH_LIST + kind - SV_ANIM_LENGTH_LIST
                                           : kind - SV_ANIM_LENGTH;
    state.heap->items[SV_UNIT] = svg_value(r, doc, base, owner, attr, 0);
    state.heap->items[SV_VALUE] = svg_value(r, doc, base, owner, attr, 1);
  }
  ZxValue result = svg_wrap(r, doc, kind, state);
  if (kind >= SV_LENGTH_LIST && kind <= SV_STRING_LIST) {
    state.heap->items[SV_MATRIX] = result;
    state.heap->items[SV_UNIT] = zx_array(r, NULL, 0);
    svg_list_read(r, state);
  }
  r->roots = roots.parent;
  return result;
}

static int svg_parse_value(ZxValue *s, const char *text) {
  int kind = (int)s[SV_KIND].number;
  if (kind == SV_RATIO) {
    size_t n = strcspn(text, " \t\n\r");
    for (int i = 1; i <= 10; i++) {
      if (strlen(svg_alignments[i]) == n && !strncmp(text, svg_alignments[i], n)) {
        const char *mode = text + n;
        mode += strspn(mode, " \t\n\r");
        if (*mode && strcmp(mode, "meet") && strcmp(mode, "slice")) {
          return 0;
        }
        s[SV_UNIT] = zx_number(i);
        s[SV_VALUE] = zx_number(!strcmp(mode, "slice") ? 2 : 1);
        return 1;
      }
    }
    return 0;
  }
  char *end;
  float v = (float)ascii_strtod(text, &end);
  if (text == end || !isfinite(v)) {
    return 0;
  }
  const char *const *units = kind == SV_ANGLE ? svg_angles : svg_lengths;
  for (int i = 1; i <= (kind == SV_ANGLE ? 4 : 10); i++) {
    if (!strcmp(end, units[i])) {
      s[SV_UNIT] = zx_number(i);
      s[SV_VALUE] = zx_number(v);
      return 1;
    }
  }
  return 0;
}

static double svg_factor(ZxRuntime *r, ZxValue *s, int unit) {
  if (s[SV_KIND].number == SV_ANGLE) {
    return unit == 3 ? 180 / acos(-1) : unit == 4 ? 0.9 : 1;
  }
  const double factors[] = {0, 1, 0, 0, 0, 1, 96 / 2.54, 96 / 25.4, 96, 96 / 72.0, 16};
  if (unit < 2 || unit > 4) {
    return factors[unit];
  }
  if (s[SV_OWNER].type != ZX_USERDATA) {
    return 0;
  }
  Node *owner = unwrap(s[SV_OWNER]);
  if (unit == 3 || unit == 4) {
    return font_size_of(r, owner, NULL) * (unit == 3 ? 1 : 0.5);
  }
  Node *viewport = parent(owner);
  while (viewport &&
         !(viewport->html.type == HTML_ELEMENT && viewport->html.ns == HTML_NS_SVG &&
           !strcmp(viewport->html.name, "svg"))) {
    viewport = parent(viewport);
  }
  if (!viewport) {
    return 0;
  }
  double w = number_attr(viewport, "width", 300),
         h = number_attr(viewport, "height", 150);
  char key[64];
  member_name(s[SV_ATTR], key);
  return (token_in("y y1 y2 cy ry fy height markerHeight refY", key) ? h
          : token_in("r fr", key) ? hypot(w, h) / sqrt(2)
                                  : w) /
         100;
}

static double svg_user_value(ZxRuntime *r, ZxValue *s) {
  return (float)(s[SV_VALUE].number * svg_factor(r, s, (int)s[SV_UNIT].number));
}

static double svg_specified(ZxRuntime *r, ZxValue *s, int unit, double value) {
  if (s[SV_KIND].number == SV_ANGLE && unit == 4) {
    return (float)value * (10.0f / 9.0f);
  }
  double factor = svg_factor(r, s, unit);
  if (!factor) {
    throw_dom_exception(r, "NotSupportedError", "Cannot resolve a relative SVG unit");
  }
  return (float)(value / factor);
}

static ZxValue svg_text(ZxRuntime *r, ZxValue *s) {
  int unit = (int)s[SV_UNIT].number, kind = (int)s[SV_KIND].number;
  char out[96];
  if (kind == SV_RATIO) {
    snprintf(out, sizeof out, "%s %s", svg_alignments[unit],
             s[SV_VALUE].number == 2 ? "slice" : "meet");
  } else {
    char number[48];
    computed_number(number, sizeof number, s[SV_VALUE].number);
    snprintf(out, sizeof out, "%s%s", number,
             kind == SV_ANGLE ? svg_angles[unit] : svg_lengths[unit]);
  }
  return zx_utf8(r, out);
}

static void svg_transform_set(ZxRuntime *r, ZxValue *s, int type, const ZxValue *args,
                              size_t n) {
  double m[16], v[3] = {0};
  geo_identity(m);
  int need = type == 4 ? 3 : type == 2 || type == 3 ? 2 : 1;
  if (n < (size_t)need) {
    dom_exception(r, "TypeError", "Missing SVG transform parameters");
  }
  if (type == 1) {
    ZxValue *other = geo_state(r, args[0], GEO_SVG_MATRIX);
    for (int i = 0; i < 16; i++) {
      m[i] = other[GEO_DATA + i].number;
    }
  } else {
    for (int i = 0; i < need; i++) {
      v[i] = svg_float(r, args[i]);
    }
    if (type == 2) {
      geo_translate(m, v[0], v[1], 0);
    }
    if (type == 3) {
      m[0] = v[0];
      m[5] = v[1];
    }
    if (type == 4) {
      geo_translate(m, v[1], v[2], 0);
      geo_rotate(m, 0, 0, 1, v[0]);
      geo_translate(m, -v[1], -v[2], 0);
    }
    if (type == 5 || type == 6) {
      m[type == 5 ? 4 : 1] = tan(v[0] * acos(-1) / 180);
    }
  }
  ZxValue *matrix = geo_state(r, s[SV_MATRIX], GEO_SVG_MATRIX);
  for (int i = 0; i < 16; i++) {
    matrix[GEO_DATA + i] = zx_number(m[i]);
  }
  s[SV_CX] = zx_number(v[1]);
  s[SV_CY] = zx_number(v[2]);
  s[SV_UNIT] = zx_number(type);
  s[SV_VALUE] = zx_number(type >= 4 ? v[0] : 0);
}

/* Each list owns item data, not the JS wrappers. Two getItem calls return
 * different objects that continue to share the value even after removal. */
static Node *svg_document(ZxRuntime *r, ZxValue owner) {
  ZxValue doc = tree_document(unwrap(owner));
  return doc.type == ZX_USERDATA ? unwrap(doc) : active_document(r);
}

static int svg_item_kind(int kind) {
  return kind == SV_LENGTH_LIST   ? SV_LENGTH
         : kind == SV_NUMBER_LIST ? SV_NUMBER
                                  : SV_TRANSFORM;
}

static ZxValue svg_item_wrap(ZxRuntime *r, ZxValue *s, ZxValue data) {
  int kind = (int)s[SV_KIND].number;
  if (kind == SV_STRING_LIST) {
    return data;
  }
  Node *doc = svg_document(r, s[SV_OWNER]);
  if (kind == SV_POINT_LIST) {
    ZxValue proto = node_prototype(r, doc, node_class_named("SVGPoint"));
    return webidl_instance(r, HOST_GEOMETRY_KEY, "SVGPoint", data, proto);
  }
  return svg_wrap(r, doc, svg_item_kind(kind), data);
}

static void svg_attach(int kind, ZxValue data, ZxValue list) {
  if (data.type == ZX_STRING) {
    return;
  }
  ZxValue *v = data.heap->items;
  if (kind == SV_POINT_LIST) {
    v[GEO_DATA + 4] = list;
  } else {
    v[SV_LIST] = list;
    v[SV_OWNER] = list.type == ZX_ARRAY ? list.heap->items[SV_OWNER] : zx_void();
    v[SV_ATTR] = list.type == ZX_ARRAY ? list.heap->items[SV_ATTR] : zx_void();
    v[SV_LOCKED] =
        zx_boolean(list.type == ZX_ARRAY && zx_truth(list.heap->items[SV_LOCKED]));
  }
}

static ZxValue svg_new_item(ZxRuntime *r, ZxValue *s, ZxValue source) {
  int kind = (int)s[SV_KIND].number;
  if (kind == SV_STRING_LIST) {
    return zx_text(r, source);
  }
  Node *doc = svg_document(r, s[SV_OWNER]);
  if (kind == SV_POINT_LIST) {
    double p[4] = {0};
    if (source.type != ZX_VOID) {
      geo_state(r, source, GEO_SVG_POINT);
      ZxValue point = webidl_state(r, source, HOST_GEOMETRY_KEY);
      if (point.heap->length == GEO_DATA + 4) {
        push(r, point, zx_void());
      }
      if (point.heap->items[GEO_DATA + 4].type == ZX_VOID) {
        return point;
      }
      ZxValue *v = point.heap->items;
      p[0] = v[GEO_DATA].number;
      p[1] = v[GEO_DATA + 1].number;
    }
    ZxValue point = geo_make(r, doc, GEO_SVG_POINT, p, 1, NULL);
    ZxValue data = webidl_state(r, point, HOST_GEOMETRY_KEY);
    push(r, data, zx_void());
    return data;
  }
  int item = svg_item_kind(kind);
  ZxValue value = svg_value(r, doc, item, zx_void(), zx_void(), 0);
  ZxValue data = webidl_state(r, value, HOST_SVG_KEY);
  if (source.type != ZX_VOID) {
    ZxValue *old = svg_slots(r, source, item), *v = data.heap->items;
    if (old[SV_OWNER].type == ZX_VOID && old[SV_LIST].type == ZX_VOID) {
      return webidl_state(r, source, HOST_SVG_KEY);
    }
    if (item == SV_TRANSFORM) {
      svg_transform_set(r, v, 1, old + SV_MATRIX, 1);
      v[SV_CX] = old[SV_CX];
      v[SV_CY] = old[SV_CY];
    } else if (old[SV_LIST].type == ZX_VOID && old[SV_OWNER].type == ZX_USERDATA) {
      field(r, source, "value");
    }
    v[SV_UNIT] = old[SV_UNIT];
    v[SV_VALUE] = old[SV_VALUE];
  }
  return data;
}

static int svg_numbers(const char **at, ZxValue *values, int max) {
  const char *p = *at;
  int n = 0;
  while (n < max) {
    p += strspn(p, " \n\t\r");
    if (n && *p == ',') {
      p++;
      p += strspn(p, " \n\t\r");
    }
    char *end;
    float v = (float)ascii_strtod(p, &end);
    if (p == end || !isfinite(v)) {
      break;
    }
    values[n++] = zx_number(v);
    p = end;
  }
  *at = p;
  return n;
}

static const char *const svg_ops[] = {NULL,     "matrix", "translate", "scale",
                                      "rotate", "skewX",  "skewY"};

static int svg_parse_transform(ZxRuntime *r, ZxValue *v, const char **at) {
  const char *p = *at;
  int op = 1;
  while (op <= 6 && strncmp(p, svg_ops[op], strlen(svg_ops[op]))) {
    op++;
  }
  if (op > 6) {
    return 0;
  }
  p += strlen(svg_ops[op]);
  p += strspn(p, " \t\n\r");
  if (*p++ != '(') {
    return 0;
  }
  ZxValue values[6] = {zx_number(0), zx_number(0), zx_number(0)};
  int n = svg_numbers(&p, values, 6);
  p += strspn(p, " \n\t\r");
  if (*p != ')' || !n) {
    return 0;
  }
  if (op == 1) {
    if (n != 6) {
      return 0;
    }
    ZxValue *m = geo_state(r, v[SV_MATRIX], GEO_SVG_MATRIX);
    for (int i = 0; i < 6; i++) {
      m[GEO_DATA + geo_affine[i]] = values[i];
    }
  } else {
    int need = op == 4 ? 3 : op <= 3 ? 2 : 1;
    if (n != need && n != 1) {
      return 0;
    }
    if (op == 3 && n == 1) {
      values[1] = values[0];
    }
    svg_transform_set(r, v, op, values, need);
  }
  *at = p + 1;
  return 1;
}

static void svg_list_indices(ZxRuntime *, ZxValue *, size_t);

static void svg_list_read(ZxRuntime *r, ZxValue state) {
  ZxValue *s = state.heap->items;
  int kind = (int)s[SV_KIND].number;
  char attr[64];
  member_name(s[SV_ATTR], attr);
  const char *p = attribute(unwrap(s[SV_OWNER]), attr);
  ZxValue text = p ? zx_utf8(r, p) : zx_null();
  if (zx_same_value(text, s[SV_VALUE])) {
    return;
  }
  s[SV_VALUE] = text;
  ZxValue items = s[SV_UNIT];
  size_t old = items.heap->length;
  /* Replacing an attribute leaves existing wrappers associated with the
   * attribute for serialization. Only explicit list removals detach them. */
  items.heap->length = 0;
  if (p && kind == SV_STRING_LIST && !strcmp(attr, "systemLanguage")) {
    /* Language tags are comma-separated. Empty fields, including a final
     * empty one, are significant. requiredExtensions splits on whitespace. */
    for (;;) {
      p += strspn(p, " \t\n\r");
      const char *end = p + strcspn(p, ","), *last = end;
      while (last > p && strchr(" \t\n\r", last[-1])) {
        last--;
      }
      push(r, items, zx_utf8_bytes(r, p, (size_t)(last - p)));
      if (!*end) {
        break;
      }
      p = end + 1;
    }
    svg_list_indices(r, s, old);
    return;
  }
  while (p && *p) {
    p += strspn(p, kind == SV_STRING_LIST ? " \n\t\r" : " \n\t\r,");
    if (!*p) {
      break;
    }
    ZxValue data;
    if (kind == SV_STRING_LIST) {
      size_t n = strcspn(p, " \n\t\r");
      data = zx_utf8_bytes(r, p, n);
      p += n;
    } else {
      data = svg_new_item(r, s, zx_void());
      ZxValue *v = data.heap->items;
      if (kind == SV_POINT_LIST) {
        if (svg_numbers(&p, v + GEO_DATA, 2) != 2) {
          break;
        }
      } else if (kind == SV_TRANSFORM_LIST) {
        if (!svg_parse_transform(r, v, &p)) {
          break;
        }
      } else if (kind == SV_NUMBER_LIST) {
        if (!svg_numbers(&p, v + SV_VALUE, 1)) {
          break;
        }
      } else {
        size_t n = strcspn(p, " \n\t\r,");
        char word[128];
        if (n >= sizeof word) {
          break;
        }
        memcpy(word, p, n);
        word[n] = 0;
        if (!svg_parse_value(v, word)) {
          break;
        }
        p += n;
      }
    }
    svg_attach(kind, data, state);
    push(r, items, data);
  }
  svg_list_indices(r, s, old);
}

/* Attribute writes made through a list already have their serialized value.
 * For external writes rebuild both the base and animated views. */
static void svg_lists_changed(ZxRuntime *r, Node *node, const char *attr) {
  if (node->svg_values.type == ZX_VOID) {
    return;
  }
  const char *key = attr;
  if (!token_in("points systemLanguage requiredExtensions x y dx dy rotate transform "
                "gradientTransform patternTransform values tableValues kernelMatrix",
                key)) {
    return;
  }
  for (int i = 0; i < (!strcmp(key, "points") ? 2 : 1); i++) {
    ZxValue value = field(r, node->svg_values, i ? "animatedPoints" : key);
    if (value.type == ZX_VOID) {
      continue;
    }
    ZxValue state = webidl_state(r, value, HOST_SVG_KEY);
    ZxValue *s = state.heap->items;
    int kind = (int)s[SV_KIND].number;
    if (kind >= SV_ANIM_LENGTH_LIST && kind <= SV_ANIM_TRANSFORM_LIST) {
      svg_list_read(r, webidl_state(r, s[SV_UNIT], HOST_SVG_KEY));
      svg_list_read(r, webidl_state(r, s[SV_VALUE], HOST_SVG_KEY));
    } else if (kind >= SV_LENGTH_LIST && kind <= SV_STRING_LIST) {
      svg_list_read(r, state);
    }
  }
}

static ZxValue svg_item_text(ZxRuntime *r, int kind, ZxValue data) {
  if (kind == SV_STRING_LIST) {
    return data;
  }
  ZxValue *v = data.heap->items;
  if (kind == SV_NUMBER_LIST || kind == SV_LENGTH_LIST) {
    return svg_text(r, v);
  }
  double numbers[6];
  int n = 2, op = 0;
  if (kind == SV_POINT_LIST) {
    numbers[0] = v[GEO_DATA].number;
    numbers[1] = v[GEO_DATA + 1].number;
  } else {
    ZxValue *m = geo_state(r, v[SV_MATRIX], GEO_SVG_MATRIX) + GEO_DATA;
    op = (int)v[SV_UNIT].number;
    if (op == 1) {
      n = 6;
      for (int i = 0; i < n; i++) {
        numbers[i] = m[geo_affine[i]].number;
      }
    } else if (op == 2) {
      numbers[0] = m[12].number;
      numbers[1] = m[13].number;
    } else if (op == 3) {
      numbers[0] = m[0].number;
      numbers[1] = m[5].number;
    } else {
      numbers[0] = v[SV_VALUE].number;
      n = 1;
      if (op == 4 && (v[SV_CX].number || v[SV_CY].number)) {
        n = 3;
        numbers[1] = v[SV_CX].number;
        numbers[2] = v[SV_CY].number;
      }
    }
  }
  char text[384] = {0};
  size_t len = 0;
  if (op) {
    len = snprintf(text, sizeof text, "%s(", svg_ops[op]);
  }
  for (int i = 0; i < n; i++) {
    char num[48];
    computed_number(num, sizeof num, numbers[i]);
    if (i) {
      text[len++] = ' ';
    }
    size_t size = strlen(num);
    memcpy(text + len, num, size);
    len += size;
  }
  if (op) {
    text[len++] = ')';
  }
  return zx_utf8_bytes(r, text, len);
}

static void svg_list_write(ZxRuntime *r, ZxValue state) {
  if (state.type != ZX_ARRAY) {
    return;
  }
  ZxValue *s = state.heap->items;
  char attr[64];
  member_name(s[SV_ATTR], attr);
  ZxValue items = s[SV_UNIT];
  size_t n = items.heap->length;
  ZxValue pieces = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &pieces, 1};
  r->roots = &roots;
  for (size_t i = 0; i < n; i++) {
    push(r, pieces, svg_item_text(r, (int)s[SV_KIND].number, items.heap->items[i]));
  }
  ZxValue sep = zx_utf8(r, !strcmp(attr, "systemLanguage") ? "," : " ");
  s[SV_VALUE] = n ? zx_array_join(r, pieces, sep) : zx_null();
  write_attribute(r, unwrap(s[SV_OWNER]), attr, s[SV_VALUE], !n);
  r->roots = roots.parent;
}

static void svg_writable(ZxRuntime *r, ZxValue *s) {
  if (zx_truth(s[SV_LOCKED])) {
    throw_dom_exception(r, "NoModificationAllowedError",
                        "Animated SVG values are read-only");
  }
}

enum {
  SL_LENGTH,
  SL_COUNT,
  SL_CLEAR,
  SL_INITIALIZE,
  SL_GET,
  SL_INSERT,
  SL_REPLACE,
  SL_REMOVE,
  SL_APPEND,
  SL_FROM_MATRIX,
  SL_CONSOLIDATE,
  SL_ITERATE
};

static ZxValue svg_list_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  ZxValue state = webidl_state(r, call[0], HOST_SVG_KEY), *s = state.heap->items;
  int kind = (int)s[SV_KIND].number;
  int indexed = args[0].type == ZX_ARRAY;
  int slot = indexed ? (int)args[0].heap->items[0].number : (int)args[0].number;
  int op = slot % 32;
  if (slot / 32 != kind) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  ZxValue items = s[SV_UNIT];
  size_t argc = args[1].heap->length - 1;
  if (op <= SL_COUNT) {
    return zx_number(items.heap->length);
  }
  if (op == SL_ITERATE) {
    return zx_list_iterator(r, call[0], 0, 1);
  }
  if ((indexed && op == SL_REPLACE && !argc) ||
      (!indexed && argc < (op == SL_REPLACE || op == SL_INSERT      ? 2u
                           : op == SL_CLEAR || op == SL_CONSOLIDATE ? 0u
                                                                    : 1u))) {
    dom_exception(r, "TypeError", "Missing SVG list argument");
  }
  if (op == SL_FROM_MATRIX) {
    ZxValue result = svg_value(r, svg_document(r, s[SV_OWNER]), SV_TRANSFORM, zx_void(),
                               zx_void(), 0);
    svg_transform_set(r, svg_slots(r, result, SV_TRANSFORM), 1, call + 1, 1);
    return result;
  }
  if (op != SL_GET) {
    svg_writable(r, s);
  }
  size_t index = indexed ? (size_t)args[0].heap->items[1].number
                 : op == SL_GET || op == SL_REMOVE     ? webidl_uint32(r, call[1])
                 : op == SL_INSERT || op == SL_REPLACE ? webidl_uint32(r, call[2])
                                                       : 0;
  ZxValue data = zx_void();
  if (op == SL_INITIALIZE || op == SL_INSERT || op == SL_REPLACE || op == SL_APPEND) {
    if (call[1].type == ZX_VOID && kind != SV_STRING_LIST) {
      dom_exception(r, "TypeError", "Expected an SVG list item");
    }
    data = svg_new_item(r, s, call[1]);
  }
  size_t old = items.heap->length;
  if ((op == SL_GET || op == SL_REPLACE || op == SL_REMOVE) && index >= old) {
    if (indexed && op == SL_GET) {
      return zx_void();
    }
    throw_dom_exception(r, "IndexSizeError", "SVG item index out of range");
  }
  if (op == SL_GET) {
    return svg_item_wrap(r, s, items.heap->items[index]);
  }
  if (op == SL_CONSOLIDATE) {
    if (!old) {
      return zx_null();
    }
    double product[16];
    geo_identity(product);
    for (size_t i = 0; i < old; i++) {
      ZxValue *m =
          geo_state(r, items.heap->items[i].heap->items[SV_MATRIX], GEO_SVG_MATRIX);
      double next[16];
      for (int j = 0; j < 16; j++) {
        next[j] = m[GEO_DATA + j].number;
      }
      geo_product(product, product, next);
    }
    data = svg_new_item(r, s, zx_void());
    ZxValue *m = geo_state(r, data.heap->items[SV_MATRIX], GEO_SVG_MATRIX);
    for (int j = 0; j < 16; j++) {
      m[GEO_DATA + j] = zx_number(product[j]);
    }
  }
  if (op == SL_CLEAR || op == SL_INITIALIZE || op == SL_CONSOLIDATE) {
    for (size_t i = 0; i < old; i++) {
      svg_attach(kind, items.heap->items[i], zx_void());
    }
    items.heap->length = 0;
  } else if (op == SL_REMOVE || op == SL_REPLACE) {
    ZxValue prior = items.heap->items[index];
    svg_attach(kind, prior, zx_void());
    if (op == SL_REMOVE) {
      data = prior;
    }
    remove_index(items, index);
  } else if (op == SL_APPEND || index > old) {
    index = old;
  }
  ZxRoots roots = {r->roots, &data, 1};
  r->roots = &roots;
  if (op != SL_CLEAR && op != SL_REMOVE) {
    svg_attach(kind, data, state);
    size_t tail = items.heap->length - index;
    push(r, items, data);
    if (tail) {
      ZxValue *at = items.heap->items + index;
      memmove(at + 1, at, tail * sizeof *at);
      *at = data;
    }
  }
  svg_list_indices(r, s, old);
  svg_list_write(r, state);
  ZxValue result = op == SL_CLEAR ? zx_void() : svg_item_wrap(r, s, data);
  r->roots = roots.parent;
  return result;
}

static void svg_list_indices(ZxRuntime *r, ZxValue *s, size_t old) {
  ZxValue self = s[SV_MATRIX];
  size_t n = s[SV_UNIT].heap->length;
  for (size_t i = n; i < old; i++) {
    ZxValue pair[] = {self, zx_text(r, zx_number(i))};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_DELETE), pair, 2);
  }
  for (size_t i = old; i < n; i++) {
    ZxValue key = zx_text(r, zx_number(i)), desc = own_fields(r);
    for (int write = 0; write < 2; write++) {
      ZxValue op[] = {zx_number(s[SV_KIND].number * 32 + (write ? SL_REPLACE : SL_GET)),
                      zx_number(i)};
      put(r, desc, write ? "set" : "get",
          receiver_function(r, svg_list_call, zx_array(r, op, 2), write ? "set" : "get",
                            write));
    }
    put(r, desc, "configurable", zx_boolean(1));
    put(r, desc, "enumerable", zx_boolean(1));
    define_with(r, self, key, desc);
  }
}

static void svg_list_members(ZxRuntime *r, ZxValue proto, int kind) {
  const char *names[] = {"length",      "numberOfItems",
                         "clear",       "initialize",
                         "getItem",     "insertItemBefore",
                         "replaceItem", "removeItem",
                         "appendItem",  "createSVGTransformFromMatrix",
                         "consolidate", "values"};
  for (int op = 0; op <= SL_ITERATE; op++) {
    if ((op == SL_CONSOLIDATE || op == SL_FROM_MATRIX) && kind != SV_TRANSFORM_LIST) {
      continue;
    }
    int slot = kind * 32 + op;
    if (op <= SL_COUNT) {
      webidl_getter(r, proto, names[op], svg_list_call, slot);
      continue;
    }
    int arity = op == SL_INSERT || op == SL_REPLACE                          ? 2
                : op == SL_CLEAR || op == SL_CONSOLIDATE || op == SL_ITERATE ? 0
                                                                             : 1;
    ZxValue method =
        receiver_function(r, svg_list_call, zx_number(slot), names[op], arity);
    ZxValue key = op == SL_ITERATE ? well_known(r, "iterator") : zx_utf8(r, names[op]);
    define_with(r, proto, key, property_of(r, method, 1, op != SL_ITERATE));
  }
}

/* These are the XML spellings, in Web IDL enumeration order. The first
 * nonzero value is not always the initial value (e.g. markerUnits). */
typedef struct {
  const char *tags, *keys, *interface, *prefix, *words;
  unsigned initial;
} SvgEnumeration;

static const SvgEnumeration svg_enums[] = {
    {"feBlend", "mode", "SVGFEBlendElement", "SVG_FEBLEND_MODE_",
     "normal multiply screen darken lighten overlay color-dodge color-burn hard-light "
     "soft-light difference exclusion hue saturation color luminosity",
     1},
    {"feFuncA feFuncB feFuncG feFuncR", "type", "SVGComponentTransferFunctionElement",
     "SVG_FECOMPONENTTRANSFER_TYPE_", "identity table discrete linear gamma", 1},
    {"feColorMatrix", "type", "SVGFEColorMatrixElement", "SVG_FECOLORMATRIX_TYPE_",
     "matrix saturate hueRotate luminanceToAlpha", 1},
    {"feComposite", "operator", "SVGFECompositeElement", "SVG_FECOMPOSITE_OPERATOR_",
     "over in out atop xor arithmetic", 1},
    {"feConvolveMatrix", "edgeMode", "SVGFEConvolveMatrixElement", "SVG_EDGEMODE_",
     "duplicate wrap none", 1},
    {"feDisplacementMap", "xChannelSelector yChannelSelector",
     "SVGFEDisplacementMapElement", "SVG_CHANNEL_", "R G B A", 4},
    {"feMorphology", "operator", "SVGFEMorphologyElement", "SVG_MORPHOLOGY_OPERATOR_",
     "erode dilate", 1},
    {"feTurbulence", "stitchTiles", "SVGFETurbulenceElement", "SVG_STITCHTYPE_",
     "stitch noStitch", 2},
    {"feTurbulence", "type", "SVGFETurbulenceElement", "SVG_TURBULENCE_TYPE_",
     "fractalNoise turbulence", 2},
    {"linearGradient radialGradient", "spreadMethod", "SVGGradientElement",
     "SVG_SPREADMETHOD_", "pad reflect repeat", 1},
    {"marker", "markerUnits", "SVGMarkerElement", "SVG_MARKERUNITS_",
     "userSpaceOnUse strokeWidth", 2},
    {"marker", "orientType", "SVGMarkerElement", "SVG_MARKER_ORIENT_", "auto angle", 2},
    {"text textPath tspan", "lengthAdjust", "SVGTextContentElement", "LENGTHADJUST_",
     "spacing spacingAndGlyphs", 1},
    {"textPath", "method", "SVGTextPathElement", "TEXTPATH_METHODTYPE_",
     "align stretch", 1},
    {"textPath", "spacing", "SVGTextPathElement", "TEXTPATH_SPACINGTYPE_", "auto exact",
     2},
    {"linearGradient radialGradient", "gradientUnits", NULL, NULL,
     "userSpaceOnUse objectBoundingBox", 2},
    {"mask", "maskUnits", NULL, NULL, "userSpaceOnUse objectBoundingBox", 2},
    {"mask", "maskContentUnits", NULL, NULL, "userSpaceOnUse objectBoundingBox", 1},
    {"pattern", "patternUnits", NULL, NULL, "userSpaceOnUse objectBoundingBox", 2},
    {"pattern", "patternContentUnits", NULL, NULL, "userSpaceOnUse objectBoundingBox",
     1},
    {"filter", "filterUnits", NULL, NULL, "userSpaceOnUse objectBoundingBox", 2},
    {"filter", "primitiveUnits", NULL, NULL, "userSpaceOnUse objectBoundingBox", 1},
    {"clipPath", "clipPathUnits", NULL, NULL, "userSpaceOnUse objectBoundingBox", 1}};

static int svg_enum(const char *tag, const char *key) {
  for (size_t i = 0; i < sizeof svg_enums / sizeof *svg_enums; i++) {
    if (token_in(svg_enums[i].tags, tag) && token_in(svg_enums[i].keys, key)) {
      return (int)i;
    }
  }
  return -1;
}

static ZxValue svg_enum_member(ZxRuntime *r, ZxValue *s, Node *node, const char *attr,
                               const char *text, int set, ZxValue input) {
  const SvgEnumeration *entry = &svg_enums[(int)s[SV_UNIT].number];
  unsigned value = set ? (webidl_uint32(r, input) & 65535) : 0;
  unsigned code = 1;
  for (const char *p = entry->words; *p; code++) {
    size_t n = strcspn(p, " ");
    if (set && code == value) {
      ZxValue word = !strcmp(attr, "orient") && code == 2 ? zx_utf8(r, "0")
                                                          : zx_utf8_bytes(r, p, n);
      write_attribute(r, node, attr, word, 0);
      return zx_void();
    }
    if (!set && text && strlen(text) == n && !strncmp(p, text, n)) {
      return zx_number(code);
    }
    p += n;
    if (*p) {
      p++;
    }
  }
  if (set) {
    dom_exception(r, "TypeError", "Invalid SVG enumeration value");
  }
  if (!strcmp(attr, "orient") && text && !strcmp(text, "auto-start-reverse")) {
    return zx_number(0);
  }
  return zx_number(entry->initial);
}

static ZxValue svg_numeric_text(ZxRuntime *r, ZxValue *values, int count) {
  char out[4 * 50];
  size_t used = 0;
  for (int i = 0; i < count; i++) {
    if (i) {
      out[used++] = ' ';
    }
    computed_number(out + used, 48, values[i].number);
    used += strlen(out + used);
  }
  return zx_utf8_bytes(r, out, used);
}

static void svg_rect_read(ZxValue state) {
  if (state.heap->length <= GEO_DATA + 4) {
    return;
  }
  ZxValue *g = state.heap->items;
  const char *p = attribute(unwrap(g[GEO_DATA + 4]), "viewBox");
  if (!p || svg_numbers(&p, g + GEO_DATA, 4) != 4 || p[strspn(p, " \t\n\r")] ||
      g[GEO_DATA + 2].number < 0 || g[GEO_DATA + 3].number < 0) {
    for (int i = 0; i < 4; i++) {
      g[GEO_DATA + i] = zx_number(0);
    }
  }
}

static ZxValue svg_scalar_member(ZxRuntime *r, ZxValue *s, int set, ZxValue input) {
  char attr[64];
  member_name(s[SV_ATTR], attr);
  int kind = (int)s[SV_KIND].number;
  Node *node = unwrap(s[SV_OWNER]);
  const char *text = attribute(node, attr);
  if (kind == SV_ANIM_ENUM) {
    return svg_enum_member(r, s, node, attr, text, set, input);
  }
  if (kind == SV_ANIM_STRING) {
    if (!set) {
      if (!text && !strcmp(attr, "href")) {
        text = attribute(node, "xlink:href");
      }
      return zx_utf8(r, text ? text : "");
    }
    write_attribute(r, node, attr, zx_text(r, input), 0);
    return zx_void();
  }
  if (kind == SV_ANIM_BOOL) {
    if (!set) {
      return zx_boolean(text && !strcmp(text, "true"));
    }
    write_attribute(r, node, attr, zx_utf8(r, zx_truth(input) ? "true" : "false"), 0);
    return zx_void();
  }
  double value = 0;
  if (set) {
    value = kind == SV_ANIM_INTEGER ? (double)(int32_t)webidl_uint32(r, input)
                                    : svg_float(r, input);
    text = attribute(node, attr);
  }
  int axis = (int)s[SV_VALUE].number;
  ZxValue pair[] = {s[SV_UNIT], s[SV_UNIT]};
  if (text) {
    const char *p = text;
    int n = svg_numbers(&p, pair, axis ? 2 : 1);
    if (n == 1 && !strcmp(attr, "offset") && !strcmp(node->html.name, "stop") &&
        *p == '%') {
      pair[0] = zx_number(pair[0].number / 100);
      p++;
    }
    if (!n || p[strspn(p, " \n\t\r")] ||
        (kind == SV_ANIM_INTEGER && (trunc(pair[0].number) != pair[0].number ||
                                     trunc(pair[1].number) != pair[1].number))) {
      pair[0] = pair[1] = s[SV_UNIT];
    } else if (n == 1) {
      pair[1] = pair[0];
    }
  }
  if (!set) {
    return pair[axis == 2];
  }
  pair[axis == 2] = zx_number(value);
  write_attribute(
      r, node, attr,
      svg_numeric_text(r, pair, axis && pair[0].number != pair[1].number ? 2 : 1), 0);
  return zx_void();
}

static int svg_scalar_type(const char *tag, const char *key, const char **attr,
                           int *axis, int *initial) {
  if (!strcmp(key, "className")) {
    *attr = "class";
    return SV_ANIM_STRING;
  }
  if (!strcmp(key, "target") && !strcmp(tag, "a")) {
    return SV_ANIM_STRING;
  }
  if (!strcmp(key, "href") &&
      token_in("a animate animateMotion animateTransform feImage filter image "
               "linearGradient mpath pattern radialGradient script set textPath use",
               tag)) {
    return SV_ANIM_STRING;
  }
  if (!strcmp(key, "viewBox") && token_in("svg symbol marker pattern view", tag)) {
    return SV_ANIM_RECT;
  }
  if (!strcmp(key, "pathLength") &&
      token_in("circle ellipse line path polygon polyline rect", tag)) {
    return SV_ANIM_NUMBER;
  }
  if (!strcmp(key, "offset") && !strcmp(tag, "stop")) {
    return SV_ANIM_NUMBER;
  }
  if (!strcmp(key, "orientType") && !strcmp(tag, "marker")) {
    *attr = "orient";
  }
  int index = svg_enum(tag, key);
  if (index >= 0) {
    *initial = index;
    return SV_ANIM_ENUM;
  }
  if (strncmp(tag, "fe", 2)) {
    return -1;
  }
  if (!strcmp(key, "in1") &&
      token_in("feBlend feColorMatrix feComponentTransfer feComposite feConvolveMatrix "
               "feDiffuseLighting feDisplacementMap feDropShadow feGaussianBlur "
               "feMergeNode feMorphology feOffset feSpecularLighting feTile",
               tag)) {
    *attr = "in";
    return SV_ANIM_STRING;
  }
  if (!strcmp(key, "in2") && token_in("feBlend feComposite feDisplacementMap", tag)) {
    return SV_ANIM_STRING;
  }
  if (!strcmp(tag, "feConvolveMatrix")) {
    if (!strcmp(key, "preserveAlpha")) {
      return SV_ANIM_BOOL;
    }
    if (token_in("targetX targetY", key)) {
      return SV_ANIM_INTEGER;
    }
  }
  if (!strcmp(tag, "feTurbulence") && !strcmp(key, "numOctaves")) {
    *initial = 1;
    return SV_ANIM_INTEGER;
  }

  static const struct {
    const char *tags, *name;
    int initial;
  } pairs[] = {
      {"feGaussianBlur", "stdDeviation", 0},
      {"feDropShadow", "stdDeviation", 2},
      {"feMorphology", "radius", 0},
      {"feTurbulence", "baseFrequency", 0},
      {"feConvolveMatrix", "order", 3},
      {"feConvolveMatrix feDiffuseLighting feSpecularLighting", "kernelUnitLength", 0}};

  for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++) {
    size_t n = strlen(pairs[i].name);
    if (!strncmp(key, pairs[i].name, n) && (key[n] == 'X' || key[n] == 'Y') &&
        !key[n + 1] && token_in(pairs[i].tags, tag)) {
      *attr = pairs[i].name;
      *axis = key[n] == 'X' ? 1 : 2;
      *initial = pairs[i].initial;
      return !strcmp(*attr, "order") ? SV_ANIM_INTEGER : SV_ANIM_NUMBER;
    }
  }

  static const struct {
    const char *tags, *names;
    int initial;
  } numbers[] = {{"feFuncA feFuncB feFuncG feFuncR", "amplitude exponent slope", 1},
                 {"feFuncA feFuncB feFuncG feFuncR", "intercept offset", 0},
                 {"feComposite", "k1 k2 k3 k4", 0},
                 {"feConvolveMatrix", "bias divisor", 0},
                 {"feDiffuseLighting", "diffuseConstant surfaceScale", 1},
                 {"feDisplacementMap", "scale", 0},
                 {"feDistantLight", "azimuth elevation", 0},
                 {"feDropShadow", "dx dy", 2},
                 {"feOffset", "dx dy", 0},
                 {"fePointLight feSpotLight", "x y z", 0},
                 {"feSpecularLighting", "specularConstant surfaceScale", 1},
                 {"feSpotLight feSpecularLighting", "specularExponent", 1},
                 {"feSpotLight", "limitingConeAngle pointsAtX pointsAtY pointsAtZ", 0},
                 {"feTurbulence", "seed", 0}};

  for (size_t i = 0; i < sizeof numbers / sizeof *numbers; i++) {
    if (token_in(numbers[i].tags, tag) && token_in(numbers[i].names, key)) {
      *initial = numbers[i].initial;
      return SV_ANIM_NUMBER;
    }
  }
  if (token_in("feBlend feColorMatrix feComponentTransfer feComposite feConvolveMatrix "
               "feDiffuseLighting feDisplacementMap feDropShadow feFlood "
               "feGaussianBlur feImage feMerge feMorphology feOffset "
               "feSpecularLighting feTile feTurbulence",
               tag)) {
    if (token_in("x y width height", key)) {
      return SV_ANIM_LENGTH;
    }
    if (!strcmp(key, "result")) {
      return SV_ANIM_STRING;
    }
  }
  return -1;
}

static void svg_sample_length(ZxRuntime *, Node *, const char *, ZxValue *);

static ZxValue svg_value_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number, kind = abs(op) / 32, key = abs(op) % 32;
  ZxValue *call = args[1].heap->items, *s = svg_slots(r, call[0], kind);
  size_t n = args[1].heap->length - 1;
  ZxValue first = n ? call[1] : zx_void();
  if (kind >= SV_ANIM_NUMBER) {
    return svg_scalar_member(r, s, op < 0, first);
  }
  if (kind >= SV_ANIM_LENGTH) {
    return s[key == 1 ? SV_UNIT : SV_VALUE];
  }
  if (kind == SV_TRANSFORM) {
    if (key <= 3) {
      return s[key == 1 ? SV_UNIT : key == 2 ? SV_VALUE : SV_MATRIX];
    }
    svg_writable(r, s);
    svg_transform_set(r, s, key - 3, call + 1, n);
    svg_list_write(r, s[SV_LIST]);
    return zx_void();
  }
  char attr[64];
  Node *owner = NULL;
  if (s[SV_OWNER].type == ZX_USERDATA && s[SV_LIST].type == ZX_VOID) {
    owner = unwrap(s[SV_OWNER]);
    member_name(s[SV_ATTR], attr);
    const char *text = attribute(owner, attr);
    if (!text || !svg_parse_value(s, text)) {
      s[SV_UNIT] = zx_number(kind == SV_RATIO ? 6 : 1);
      s[SV_VALUE] = zx_number(kind == SV_RATIO);
    }
    if (kind == SV_LENGTH && zx_truth(s[SV_LOCKED])) {
      svg_sample_length(r, owner, attr, s);
    }
  }
  if (op > 0 && key < 5) {
    if (kind == SV_RATIO) {
      return s[key == 1 ? SV_UNIT : SV_VALUE];
    }
    if (kind == SV_NUMBER) {
      return s[SV_VALUE];
    }
    if (key == 1) {
      return s[SV_UNIT];
    }
    if (key == 2) {
      return zx_number(svg_user_value(r, s));
    }
    if (key == 3) {
      return s[SV_VALUE];
    }
    return svg_text(r, s);
  }
  if (zx_truth(s[SV_LOCKED])) {
    throw_dom_exception(r, "NoModificationAllowedError",
                        "Animated SVG values are read-only");
  }
  if (kind == SV_RATIO) {
    unsigned v = webidl_uint32(r, first) & 65535;
    if (!v || v > (key == 1 ? 10u : 2u)) {
      throw_dom_exception(r, "NotSupportedError", "Invalid aspect ratio mode");
    }
    s[key == 1 ? SV_UNIT : SV_VALUE] = zx_number(v);
  } else if (kind == SV_NUMBER || key == 3) {
    s[SV_VALUE] = zx_number(svg_float(r, first));
  } else if (key == 2) {
    s[SV_VALUE] =
        zx_number(svg_specified(r, s, (int)s[SV_UNIT].number, svg_float(r, first)));
  } else if (key == 4) {
    char *text = zx_to_utf8(r, zx_text(r, first));
    int ok = svg_parse_value(s, text);
    free(text);
    if (!ok) {
      throw_dom_exception(r, "SyntaxError", "Invalid SVG value");
    }
  } else {
    if (n < (key == 5 ? 2u : 1u)) {
      dom_exception(r, "TypeError", "Missing unit argument");
    }
    unsigned unit = webidl_uint32(r, first) & 65535;
    double value = key == 5 ? svg_float(r, call[2]) : svg_user_value(r, s);
    if (!unit || unit > (kind == SV_ANGLE ? 4u : 10u)) {
      throw_dom_exception(r, "NotSupportedError", "Invalid SVG unit");
    }
    if (key == 6) {
      value = svg_specified(r, s, unit, value);
    }
    s[SV_UNIT] = zx_number(unit);
    s[SV_VALUE] = zx_number(value);
  }
  if (s[SV_LIST].type == ZX_ARRAY) {
    svg_list_write(r, s[SV_LIST]);
  } else if (owner) {
    write_attribute(r, owner, attr, svg_text(r, s), 0);
  }
  return zx_void();
}

static Node *svg_viewport(Node *);

static ZxValue svg_attribute_value(ZxRuntime *r, Node *node, const char *key) {
  const char *tag = node->html.name;
  if (token_in("ownerSVGElement viewportElement", key)) {
    return handle(svg_viewport(node));
  }
  if (!strcmp(key, "crossOrigin") && token_in("image feImage script", tag)) {
    const char *mode = attribute(node, "crossorigin");
    return !mode ? zx_null()
                 : zx_utf8(r, !strcasecmp(mode, "use-credentials") ? "use-credentials"
                                                                   : "anonymous");
  }
  int axis = 0, initial = 0;
  const char *attr = key;
  int kind = svg_scalar_type(tag, key, &attr, &axis, &initial);
  if (token_in("polygon polyline", tag) && token_in("points animatedPoints", key)) {
    kind = SV_POINT_LIST;
    attr = "points";
  }
  if (token_in("systemLanguage requiredExtensions", key)) {
    kind = SV_STRING_LIST;
  }
  if (token_in("text tspan", tag) && token_in("x y dx dy", key)) {
    kind = SV_ANIM_LENGTH_LIST;
  }
  if ((token_in("text tspan", tag) && !strcmp(key, "rotate")) ||
      (!strcmp(tag, "feColorMatrix") && !strcmp(key, "values")) ||
      (!strcmp(tag, "feConvolveMatrix") && !strcmp(key, "kernelMatrix")) ||
      (token_in("feFuncA feFuncB feFuncG feFuncR", tag) &&
       !strcmp(key, "tableValues"))) {
    kind = SV_ANIM_NUMBER_LIST;
  }
  if ((!strcmp(key, "transform") &&
       token_in("svg g a circle ellipse rect path line polygon polyline text image use "
                "foreignObject switch clipPath",
                tag)) ||
      (token_in("linearGradient radialGradient", tag) &&
       !strcmp(key, "gradientTransform")) ||
      (!strcmp(tag, "pattern") && !strcmp(key, "patternTransform"))) {
    kind = SV_ANIM_TRANSFORM_LIST;
  }
  if (!strcmp(key, "preserveAspectRatio") &&
      token_in("svg view image marker pattern symbol feImage", tag)) {
    kind = SV_ANIM_RATIO;
  }
  if (!strcmp(key, "orientAngle") && !strcmp(tag, "marker")) {
    kind = SV_ANIM_ANGLE;
    attr = "orient";
  }

  static const struct {
    const char *tags, *attrs;
  } lengths[] = {
      {"rect", "x y width height rx ry"},
      {"circle", "cx cy r"},
      {"ellipse", "cx cy rx ry"},
      {"line linearGradient", "x1 x2 y1 y2"},
      {"radialGradient", "cx cy r fx fy fr"},
      {"marker", "refX refY markerWidth markerHeight"},
      {"svg use image pattern mask foreignObject filter", "x y width height"},
      {"text tspan textPath", "textLength"},
      {"textPath", "startOffset"}};

  for (size_t i = 0; i < sizeof lengths / sizeof *lengths; i++) {
    if (token_in(lengths[i].tags, tag) && token_in(lengths[i].attrs, key)) {
      kind = SV_ANIM_LENGTH;
    }
  }
  if (kind < 0) {
    return zx_void();
  }
  if (node->svg_values.type == ZX_VOID) {
    node->svg_values = own_fields(r);
  }
  ZxValue result = field(r, node->svg_values, key);
  if (result.type == ZX_VOID) {
    ZxValue owner = tree_document(node);
    Node *doc = owner.type == ZX_USERDATA ? unwrap(owner) : active_document(r);
    result = svg_value(r, doc, kind, node->self, zx_utf8(r, attr),
                       !strcmp(key, "animatedPoints"));
    if (kind >= SV_ANIM_NUMBER) {
      ZxValue *data = svg_slots(r, result, kind);
      data[SV_UNIT] = zx_number(initial);
      data[SV_VALUE] = zx_number(axis);
    }
    put(r, node->svg_values, key, result);
  }
  return result;
}

static void svg_constants(ZxRuntime *r, ZxValue type, ZxValue proto, const char *prefix,
                          const char *keys) {
  int code = 0;
  for (const char *p = keys; *p;) {
    size_t n = strcspn(p, " ");
    char name[80];
    snprintf(name, sizeof name, "%s%.*s", prefix, (int)n, p);
    ZxValue desc = property_of(r, zx_number(code++), 0, 1);
    put(r, desc, "configurable", zx_boolean(0));
    define_with(r, type, zx_utf8(r, name), desc);
    define_with(r, proto, zx_utf8(r, name), desc);
    p += n;
    if (*p) {
      p++;
    }
  }
}

static ZxValue svg_element_setter(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  Node *node = zx_userdata_data(call[0], &node_class);
  int op = (int)args[0].number;
  const char *tag = op == 0 ? "feGaussianBlur" : op == 1 ? "feDropShadow" : "marker";
  if (!node || node->html.type != HTML_ELEMENT || node->html.ns != HTML_NS_SVG ||
      strcmp(node->html.name, tag)) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  size_t n = args[1].heap->length - 1;
  if (op < 2) {
    if (n < 2) {
      dom_exception(r, "TypeError", "Expected two standard deviations");
    }
    ZxValue values[2];
    values[0] = zx_number(svg_float(r, call[1]));
    values[1] = zx_number(svg_float(r, call[2]));
    write_attribute(
        r, node, "stdDeviation",
        svg_numeric_text(r, values, values[0].number == values[1].number ? 1 : 2), 0);
  } else if (op == 2) {
    write_attribute(r, node, "orient", zx_utf8(r, "auto"), 0);
  } else {
    if (!n) {
      dom_exception(r, "TypeError", "Expected an SVG angle");
    }
    ZxValue *s = svg_slots(r, call[1], SV_ANGLE);
    if (s[SV_OWNER].type == ZX_USERDATA) {
      field(r, call[1], "value");
    }
    write_attribute(r, node, "orient", svg_text(r, s), 0);
  }
  return zx_void();
}

/* Use the same Cairo paths for bounding boxes, point containment and distance
 * measurements. Geometry queries do not require painting a visible surface. */
static int canvas_svg_path(cairo_t *, const char *);
static const char svg_shapes[] = "rect circle ellipse line polyline polygon path";

static Node *svg_viewport(Node *node) {
  for (Node *p = parent(node); p; p = parent(p)) {
    if (svg_tag(p, "svg")) {
      return p;
    }
  }
  return NULL;
}

static double svg_distance(ZxRuntime *r, Node *node, const char *name) {
  const char *text = attribute(node, name);
  ZxValue data[SV_SLOTS] = {[SV_KIND] = zx_number(SV_LENGTH),
                            [SV_OWNER] = node->self,
                            [SV_ATTR] = zx_utf8(r, name),
                            [SV_UNIT] = zx_number(1),
                            [SV_VALUE] = zx_number(0)};
  if (text) {
    svg_parse_value(data, text);
  }
  svg_sample_length(r, node, name, data);
  return svg_user_value(r, data);
}

static cairo_t *svg_outline(ZxRuntime *r, Node *node) {
  dom_raster_backend();
  cairo_surface_t *surface = raster.image_surface_create(CAIRO_FORMAT_A8, 1, 1);
  cairo_t *cr = raster.create(surface);
  raster.surface_destroy(surface);
  const char *tag = node->html.name;
  if (!strcmp(tag, "rect") || !strcmp(tag, "image") || !strcmp(tag, "foreignObject")) {
    double x = svg_distance(r, node, "x"), y = svg_distance(r, node, "y"),
           w = svg_distance(r, node, "width"), h = svg_distance(r, node, "height");
    if (w > 0 && h > 0) {
      double rx = svg_distance(r, node, "rx"), ry = svg_distance(r, node, "ry");
      if (!attribute(node, "rx")) {
        rx = ry;
      }
      if (!attribute(node, "ry")) {
        ry = rx;
      }
      rx = fmin(rx, w / 2);
      ry = fmin(ry, h / 2);
      if (rx > 0 && ry > 0) {
        double half = acos(-1) / 2;
        raster.save(cr);
        raster.translate(cr, x, y);
        raster.scale(cr, rx, ry);
        raster.arc(cr, w / rx - 1, 1, 1, -half, 0);
        raster.arc(cr, w / rx - 1, h / ry - 1, 1, 0, half);
        raster.arc(cr, 1, h / ry - 1, 1, half, 2 * half);
        raster.arc(cr, 1, 1, 1, 2 * half, 3 * half);
        raster.close_path(cr);
        raster.restore(cr);
      } else {
        raster.rectangle(cr, x, y, w, h);
      }
    }
  } else if (token_in("circle ellipse", tag)) {
    double rx = svg_distance(r, node, !strcmp(tag, "circle") ? "r" : "rx"),
           ry = !strcmp(tag, "circle") ? rx : svg_distance(r, node, "ry");
    if (rx > 0 && ry > 0) {
      raster.save(cr);
      raster.translate(cr, svg_distance(r, node, "cx"), svg_distance(r, node, "cy"));
      raster.scale(cr, rx, ry);
      raster.arc(cr, 0, 0, 1, 0, 2 * acos(-1));
      raster.close_path(cr);
      raster.restore(cr);
    }
  } else if (!strcmp(tag, "line")) {
    raster.move_to(cr, svg_distance(r, node, "x1"), svg_distance(r, node, "y1"));
    raster.line_to(cr, svg_distance(r, node, "x2"), svg_distance(r, node, "y2"));
  } else if (!strcmp(tag, "path")) {
    const char *d = attribute(node, "d");
    if (d) {
      canvas_svg_path(cr, d);
    }
  } else if (token_in("polygon polyline", tag)) {
    const char *p = attribute(node, "points");
    ZxValue xy[2];
    while (p && svg_numbers(&p, xy, 2) == 2) {
      if (raster.has_current_point(cr)) {
        raster.line_to(cr, xy[0].number, xy[1].number);
      } else {
        raster.move_to(cr, xy[0].number, xy[1].number);
      }
      p += strspn(p, " \t\r\n,");
    }
    if (!strcmp(tag, "polygon")) {
      raster.close_path(cr);
    }
  }
  if (attribute(node, "fill-rule") &&
      !strcmp(attribute(node, "fill-rule"), "evenodd")) {
    raster.set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
  }
  raster.set_line_width(cr, attribute(node, "stroke-width")
                                ? fmax(0, svg_distance(r, node, "stroke-width"))
                                : 1);
  return cr;
}

static double svg_along(cairo_t *cr, double at, double *pt) {
  raster.set_tolerance(cr, 0.005);
  cairo_path_t *path = raster.copy_path_flat(cr);
  double start_x = 0, start_y = 0, x = 0, y = 0, length = 0;
  for (int i = 0; i < path->num_data;) {
    cairo_path_data_t *data = path->data + i;
    i += data->header.length;
    if (data->header.type == CAIRO_PATH_MOVE_TO) {
      x = start_x = data[1].point.x;
      y = start_y = data[1].point.y;
      continue;
    }
    double nx = data->header.type == CAIRO_PATH_CLOSE_PATH ? start_x : data[1].point.x;
    double ny = data->header.type == CAIRO_PATH_CLOSE_PATH ? start_y : data[1].point.y;
    double segment = hypot(nx - x, ny - y);
    if (pt && segment > 0 && at <= length + segment) {
      double f = fmax(0, (at - length) / segment);
      x += f * (nx - x);
      y += f * (ny - y);
      break;
    }
    length += segment;
    x = nx;
    y = ny;
  }
  if (pt) {
    pt[0] = x;
    pt[1] = y;
  }
  raster.path_destroy(path);
  return length;
}

static ZxValue svg_local_state(ZxRuntime *r, Node *node) {
  if (node->svg_values.type == ZX_VOID) {
    node->svg_values = own_fields(r);
  }
  return node->svg_values;
}

/* SVG time is in seconds. Use the document's animation sample so all the
 * animated lengths and path measurements within one task agree. */
static double svg_now(ZxRuntime *r, Node *root) {
  if (!root) {
    return 0;
  }
  ZxValue state = svg_local_state(r, root);
  ZxValue pos = field(r, state, "#time"), origin = field(r, state, "#origin");
  double t = pos.type == ZX_NUMBER ? pos.number : 0;
  if (!zx_truth(field(r, state, "#paused"))) {
    double sample = svg_document(r, root->self)->animation_time;
    if (origin.type == ZX_VOID) {
      put(r, state, "#origin", zx_number(sample));
    } else {
      t += (sample - origin.number) / 1000;
    }
  }
  return fmax(0, t);
}

static double svg_clock(const char *text) {
  if (!text) {
    return INFINITY;
  }
  char *end;
  double v = ascii_strtod(text, &end);
  if (text == end || !isfinite(v)) {
    return INFINITY;
  }
  if (*end == ':') {
    for (int i = 0; i < 2 && *end == ':'; i++) {
      const char *p = end + 1;
      double part = ascii_strtod(p, &end);
      if (end == p || part < 0 || !(part < 60)) {
        return INFINITY;
      }
      v = v * 60 + part;
    }
    return *end ? INFINITY : v;
  }
  if (!strcmp(end, "ms")) {
    return v / 1000;
  }
  if (!strcmp(end, "min")) {
    return v * 60;
  }
  if (!strcmp(end, "h")) {
    return v * 3600;
  }
  return !*end || !strcmp(end, "s") ? v : INFINITY;
}

static Node *svg_target(Node *a) {
  const char *href = attribute(a, "href");
  if (!href) {
    href = attribute(a, "xlink:href");
  }
  Node *target = parent(a);
  if (href) {
    if (*href != '#' || !href[1]) {
      return NULL;
    }
    target = zx_userdata_data(find_element(tree_root(a), href + 1, 1), &node_class);
  }
  return target && target->html.type == HTML_ELEMENT && target->html.ns == HTML_NS_SVG
             ? target
             : NULL;
}

typedef struct {
  double start, duration, end;
} SvgInterval;

static SvgInterval svg_interval(ZxRuntime *r, Node *a) {
  ZxValue state = svg_local_state(r, a), begin = field(r, state, "#begin"),
          finish = field(r, state, "#end");
  const char *start = attribute(a, "begin"), *repeat = attribute(a, "repeatCount");
  double t = begin.type == ZX_NUMBER ? begin.number : start ? svg_clock(start) : 0;
  double d = svg_clock(attribute(a, "dur"));
  if (d <= 0) {
    d = INFINITY;
  }
  double cycles = repeat && !strcmp(repeat, "indefinite")
                      ? INFINITY
                      : number_attr(a, "repeatCount", 1);
  double limit =
      fmin(svg_clock(attribute(a, "repeatDur")), d * (cycles > 0 ? cycles : 1));
  double end = fmin(t + limit, svg_clock(attribute(a, "end")));
  if (finish.type == ZX_NUMBER) {
    end = fmin(end, finish.number);
  }
  return (SvgInterval){t, d, end};
}

static void svg_sample_length(ZxRuntime *r, Node *owner, const char *name, ZxValue *s) {
  /* A local animation targets its parent. An href can instead identify
   * a sibling anywhere in this SVG fragment. */
  Node *root = attribute(owner, "id") ? svg_viewport(owner) : NULL;
  Node *scope = root ? root : owner;
  for (Node *a = first(scope); a; a = root ? following(scope, a) : next(a)) {
    if (!svg_tag(a, "animate set") || svg_target(a) != owner) {
      continue;
    }
    const char *key = attribute(a, "attributeName"), *to = attribute(a, "to"),
               *from = attribute(a, "from"), *by = attribute(a, "by");
    if (!key || strcmp(key, name) || (!to && !by)) {
      continue;
    }
    SvgInterval interval = svg_interval(r, a);
    double time = svg_now(r, svg_viewport(a));
    const char *fill = attribute(a, "fill");
    if (time < interval.start ||
        (time >= interval.end && (!fill || strcmp(fill, "freeze")))) {
      continue;
    }
    double elapsed = fmin(time, interval.end) - interval.start;
    double fraction = fmod(elapsed, interval.duration) / interval.duration;
    if (time >= interval.end && !fraction && elapsed > 0) {
      fraction = 1;
    }
    if (svg_tag(a, "set")) {
      fraction = 1;
    }
    ZxValue values[SV_SLOTS];
    memcpy(values, s, sizeof values);
    if (from && !svg_parse_value(values, from)) {
      continue;
    }
    double low = svg_user_value(r, values);
    if (!svg_parse_value(values, to ? to : by)) {
      continue;
    }
    double high = svg_user_value(r, values) + (to ? 0 : low);
    s[SV_UNIT] = zx_number(1);
    s[SV_VALUE] = zx_number((float)(low + (high - low) * fraction));
  }
}

enum {
  SM_PAUSED,
  SM_PAUSE,
  SM_RESUME,
  SM_SEEK,
  SM_TIME,
  SM_BEGIN,
  SM_BEGIN_AT,
  SM_END,
  SM_END_AT,
  SM_START,
  SM_DURATION,
  SM_TARGET
};

static const char *const svg_time_names[] = {
    "animationsPaused", "pauseAnimations", "unpauseAnimations", "setCurrentTime",
    "getCurrentTime",   "beginElement",    "beginElementAt",    "endElement",
    "endElementAt",     "getStartTime",    "getSimpleDuration", "targetElement"};

static int svg_time_arity(int op) {
  return op == SM_SEEK || op == SM_BEGIN_AT || op == SM_END_AT;
}

static ZxValue svg_time_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  ZxValue *call = args[1].heap->items;
  Node *node = zx_userdata_data(call[0], &node_class);
  int viewport = svg_tag(node, "svg");
  if (viewport ? op > SM_TIME
               : op < SM_TIME ||
                     !svg_tag(node, "animate animateMotion animateTransform set")) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  if (op == SM_TARGET) {
    return handle(svg_target(node));
  }
  if (args[1].heap->length < 1u + svg_time_arity(op)) {
    dom_exception(r, "TypeError", "Expected an SVG time");
  }
  double offset = svg_time_arity(op) ? svg_float(r, call[1]) : 0;
  double time = svg_now(r, viewport ? node : svg_viewport(node));
  if (op == SM_TIME) {
    return zx_number((float)time);
  }
  ZxValue state = svg_local_state(r, node);
  if (viewport) {
    int paused = zx_truth(field(r, state, "#paused"));
    if (op == SM_PAUSED) {
      return zx_boolean(paused);
    }
    put(r, state, "#time", zx_number(op == SM_SEEK ? fmax(0, offset) : time));
    put(r, state, "#origin", zx_number(svg_document(r, node->self)->animation_time));
    if (op != SM_SEEK) {
      put(r, state, "#paused", zx_boolean(op == SM_PAUSE));
    }
    return zx_void();
  }
  SvgInterval interval = svg_interval(r, node);
  if (op == SM_DURATION) {
    if (!isfinite(interval.duration)) {
      throw_dom_exception(r, "NotSupportedError", "Indefinite SVG animation duration");
    }
    return zx_number((float)interval.duration);
  }
  if (op == SM_START) {
    if (!isfinite(interval.start) || time >= interval.end) {
      throw_dom_exception(r, "InvalidStateError", "No current SVG animation interval");
    }
    return zx_number((float)interval.start);
  }
  if (op == SM_BEGIN || op == SM_BEGIN_AT) {
    put(r, state, "#begin", zx_number(time + offset));
    put(r, state, "#end", zx_void());
  } else if (time > interval.start && time < interval.end) {
    put(r, state, "#end", zx_number(time + offset));
  }
  return zx_void();
}

static void svg_time_members(ZxRuntime *r, ZxValue proto, const char *name) {
  int root = !strcmp(name, "SVGSVGElement");
  if (!root && strcmp(name, "SVGAnimationElement")) {
    return;
  }
  for (int op = root ? SM_PAUSED : SM_TIME; op <= (root ? SM_TIME : SM_DURATION);
       op++) {
    const char *key = svg_time_names[op];
    ZxValue method =
        receiver_function(r, svg_time_call, zx_number(op), key, svg_time_arity(op));
    define_with(r, proto, zx_utf8(r, key), property_of(r, method, 1, 1));
  }
  if (!root) {
    webidl_getter(r, proto, "targetElement", svg_time_call, SM_TARGET);
  }
}

static ZxValue document_selection(ZxRuntime *, Node *);

/* Each rendered UTF-16 position retains its boundary in the original DOM
 * text. SVG selection can span multiple tspans and collapsed white space. */
typedef struct {
  size_t offset;
  double x, y, width, rotation;
} SvgCharacter;

static void svg_text_boundary(ZxRuntime *r, Node *root, size_t offset, int end,
                              ZxValue *point) {
  for (Node *p = first(root); p; p = following(root, p)) {
    if (p->html.type != HTML_TEXT) {
      continue;
    }
    size_t n = text_content(r, p).heap->length;
    if (offset < n || (end && offset == n)) {
      point[0] = p->self;
      point[1] = zx_number(offset);
      return;
    }
    offset -= n;
  }
  point[0] = root->self;
  point[1] = zx_number(0);
}

static double svg_position_component(const char **cursor, double initial) {
  const char *p = *cursor;
  if (!p) {
    return initial;
  }
  p += strspn(p, " ,\t\n\r");
  ZxValue v;
  if (!svg_numbers(&p, &v, 1)) {
    *cursor = NULL;
    return initial;
  }
  if (!strncmp(p, "px", 2)) {
    p += 2;
  }
  *cursor = p;
  return v.number;
}

static SvgCharacter *svg_characters(ZxRuntime *r, Node *node, size_t *length,
                                    cairo_font_extents_t *font) {
  int own = !page.open;
  if (own) {
    page_open();
  }
  char mode[CSS_VALUE];
  style_value(r, node, "white-space-collapse", mode);
  ZxValue text = text_content(r, node);
  size_t count = text.heap->length;
  SvgCharacter *chars = calloc(count + 1, sizeof *chars);
  uint16_t *units = calloc(count + 1, sizeof *units);
  if (!chars || !units) {
    free(chars);
    free(units);
    page_error("Cannot lay out SVG text");
  }
  int preserve = token_in("preserve break-spaces", mode);
  size_t n = 0, pending = SIZE_MAX;
  for (size_t i = 0; i < count; i++) {
    uint16_t c = text.heap->text[i];
    if (!preserve && c < 128 && css_blank(c)) {
      if (n && pending == SIZE_MAX) {
        pending = i;
      }
      continue;
    }
    if (pending != SIZE_MAX) {
      units[n] = ' ';
      chars[n++].offset = pending;
      pending = SIZE_MAX;
    }
    units[n] = c;
    chars[n++].offset = i;
  }
  cairo_t *cr = n ? text_font(r, node, NULL, 1) : NULL;
  if (cr) {
    const char *family = attribute(node, "font-family");
    if (family) {
      char css[CSS_VALUE];
      cascaded_style(r, node, NULL, "font-family", css);
      if (!*css) {
        raster.select_font_face(cr, family, CAIRO_FONT_SLANT_NORMAL,
                                CAIRO_FONT_WEIGHT_NORMAL);
      }
    }
    raster.font_extents(cr, font);
    hb_font_t *face = shape_font(cr, font_size_of(r, node, NULL));
    size_t head = page.stop_count;
    text_stop(0, 0);
    double total = shape_word(face, units, 0, n, 1);
    shaper.font_destroy(face);
    raster.destroy(cr);
    const char *x = attribute(node, "x"), *y = attribute(node, "y"),
               *dx = attribute(node, "dx"), *dy = attribute(node, "dy"),
               *angles = attribute(node, "rotate");
    double left = 0, baseline = 0, angle = 0;
    double desired = number_attr(node, "textLength", total);
    int scale = attribute(node, "lengthAdjust") &&
                !strcmp(attribute(node, "lengthAdjust"), "spacingAndGlyphs");
    double factor = scale && total > 0 && desired >= 0 ? desired / total : 1;
    double space = !scale && desired >= 0 && n > 1 ? (desired - total) / (n - 1) : 0;
    size_t stop = head;
    for (size_t i = 0; i < n; i++) {
      while (stop + 1 < page.stop_count && page.stops[stop + 1].offset <= i) {
        stop++;
      }
      double advance = stop + 1 < page.stop_count && page.stops[stop].offset == i
                           ? page.stops[stop + 1].x - page.stops[stop].x
                           : 0;
      left = svg_position_component(&x, left) + svg_position_component(&dx, 0);
      baseline = svg_position_component(&y, baseline) + svg_position_component(&dy, 0);
      angle = svg_position_component(&angles, angle);
      chars[i].x = left;
      chars[i].y = baseline;
      chars[i].rotation = angle;
      chars[i].width = advance * factor + (i + 1 < n ? space : 0);
      left += chars[i].width;
    }
    page.stop_count = head;
  }
  free(units);
  if (own) {
    page_close();
  }
  *length = n;
  return chars;
}

static void svg_char_box(const SvgCharacter *c, const cairo_font_extents_t *font,
                         double *b) {
  double rad = c->rotation * acos(-1) / 180, co = cos(rad), si = sin(rad);
  for (int i = 0; i < 4; i++) {
    double u = i & 1 ? c->width : 0, v = i & 2 ? font->descent : -font->ascent;
    double x = c->x + u * co - v * si, y = c->y + u * si + v * co;
    b[0] = i ? fmin(b[0], x) : x;
    b[1] = i ? fmin(b[1], y) : y;
    b[2] = i ? fmax(b[2], x) : x;
    b[3] = i ? fmax(b[3], y) : y;
  }
}

enum {
  ST_COUNT,
  ST_LENGTH,
  ST_SUB,
  ST_START,
  ST_END,
  ST_EXTENT,
  ST_ANGLE,
  ST_HIT,
  ST_SELECT,
  ST_CLEAR
};

static const char *const svg_text_names[] = {
    "getNumberOfChars",     "getComputedTextLength",
    "getSubStringLength",   "getStartPositionOfChar",
    "getEndPositionOfChar", "getExtentOfChar",
    "getRotationOfChar",    "getCharNumAtPosition",
    "selectSubString",      "deselectAll"};
static const unsigned svg_text_arity[] = {0, 0, 2, 1, 1, 1, 1, 1, 2, 0};

static ZxValue svg_text_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  ZxValue *call = args[1].heap->items;
  Node *node = zx_userdata_data(call[0], &node_class);
  if (!svg_tag(node, op == ST_CLEAR ? "svg" : "text tspan textPath") ||
      args[1].heap->length <= svg_text_arity[op]) {
    dom_exception(r, "TypeError", "Invalid SVG text operation");
  }
  Node *doc = svg_document(r, node->self);
  if (op == ST_CLEAR) {
    ZxValue sel = document_selection(r, doc);
    if (sel.type == ZX_USERDATA) {
      selection_method(r, sel, "removeAllRanges", NULL, 0);
    }
    return zx_void();
  }
  double point[4] = {0};
  if (op == ST_HIT) {
    geo_point_init(r, call[1], point);
  }
  int indexed = op >= ST_SUB && op != ST_HIT;
  size_t start = indexed ? webidl_uint32(r, call[1]) : 0;
  size_t span = svg_text_arity[op] == 2 ? webidl_uint32(r, call[2]) : SIZE_MAX;
  size_t n;
  cairo_font_extents_t font = {0};
  SvgCharacter *chars = svg_characters(r, node, &n, &font);
  if (indexed && start >= n) {
    free(chars);
    throw_dom_exception(r, "IndexSizeError", "SVG character index is out of range");
  }
  size_t end = span > n - start ? n : start + span;
  if (op == ST_SELECT) {
    size_t left = chars[start].offset,
           right = end == start ? left : chars[end - 1].offset + 1;
    free(chars);
    ZxValue sel = document_selection(r, doc), points[4];
    if (sel.type == ZX_USERDATA) {
      svg_text_boundary(r, node, left, 0, points);
      svg_text_boundary(r, node, right, 1, points + 2);
      selection_method(r, sel, "setBaseAndExtent", points, 4);
    }
    return zx_void();
  }
  if (op == ST_LENGTH || op == ST_SUB || op == ST_HIT || op == ST_COUNT) {
    double result = op == ST_COUNT ? (double)n : op == ST_HIT ? -1 : 0;
    for (size_t i = start; op != ST_COUNT && i < end; i++) {
      if (op == ST_HIT) {
        double box[4];
        svg_char_box(chars + i, &font, box);
        if (point[0] >= box[0] && point[0] < box[2] && point[1] >= box[1] &&
            point[1] < box[3]) {
          result = (double)i;
          break;
        }
      } else {
        result += chars[i].width;
      }
    }
    free(chars);
    return zx_number(op == ST_HIT || op == ST_COUNT ? result : (float)result);
  }
  SvgCharacter c = chars[start];
  free(chars);
  if (op == ST_ANGLE) {
    return zx_number(c.rotation);
  }
  if (op == ST_EXTENT) {
    svg_char_box(&c, &font, point);
    point[2] -= point[0];
    point[3] -= point[1];
    return geo_make(r, doc, GEO_SVG_RECT, point, 1, NULL);
  }
  double rad = c.rotation * acos(-1) / 180;
  point[0] = c.x + (op == ST_END ? c.width * cos(rad) : 0);
  point[1] = c.y + (op == ST_END ? c.width * sin(rad) : 0);
  return geo_make(r, doc, GEO_SVG_POINT, point, 1, NULL);
}

static void svg_text_members(ZxRuntime *r, ZxValue proto, const char *name) {
  int root = !strcmp(name, "SVGSVGElement");
  if (!root && strcmp(name, "SVGTextContentElement")) {
    return;
  }
  for (int op = root ? ST_CLEAR : ST_COUNT; op <= (root ? ST_CLEAR : ST_SELECT); op++) {
    const char *key = svg_text_names[op];
    ZxValue method =
        receiver_function(r, svg_text_call, zx_number(op), key, svg_text_arity[op]);
    define_with(r, proto, zx_utf8(r, key), property_of(r, method, 1, 1));
  }
}

static void svg_set_scale(ZxRuntime *r, Node *node, ZxValue value) {
  double scale = svg_float(r, value);
  if (!svg_viewport(node)) {
    put(r, svg_local_state(r, node), "currentScale", zx_number(scale));
  }
}

static void svg_local_matrix(ZxRuntime *r, Node *node, double *m) {
  geo_identity(m);
  if (attribute(node, "transform")) {
    ZxValue pair = svg_attribute_value(r, node, "transform");
    if (pair.type != ZX_VOID) {
      ZxValue base = svg_slots(r, pair, SV_ANIM_TRANSFORM_LIST)[SV_UNIT];
      ZxValue items = svg_slots(r, base, SV_TRANSFORM_LIST)[SV_UNIT];
      for (size_t i = 0; i < items.heap->length; i++) {
        ZxValue *data =
            geo_state(r, items.heap->items[i].heap->items[SV_MATRIX], GEO_SVG_MATRIX);
        double t[16];
        for (int j = 0; j < 16; j++) {
          t[j] = data[GEO_DATA + j].number;
        }
        geo_product(m, m, t);
      }
    }
  }
  if (!svg_tag(node, "svg")) {
    return;
  }
  double w = number_attr(node, "width", 300), h = number_attr(node, "height", 150);
  if (svg_viewport(node)) {
    geo_translate(m, svg_distance(r, node, "x"), svg_distance(r, node, "y"), 0);
  } else {
    ZxValue fields = svg_local_state(r, node), zoom = field(r, fields, "currentScale"),
            point = field(r, fields, "currentTranslate");
    if (point.type != ZX_VOID) {
      ZxValue *p = geo_state(r, point, GEO_SVG_POINT) + GEO_DATA;
      geo_translate(m, p[0].number, p[1].number, 0);
    }
    if (zoom.type == ZX_NUMBER) {
      double z[16];
      geo_identity(z);
      z[0] = z[5] = zoom.number;
      geo_product(m, m, z);
    }
  }
  const char *box = attribute(node, "viewBox");
  ZxValue v[4];
  if (box && svg_numbers(&box, v, 4) == 4 && v[2].number > 0 && v[3].number > 0) {
    double sx = w / v[2].number, sy = h / v[3].number;
    const char *ratio = attribute(node, "preserveAspectRatio");
    ZxValue s[SV_SLOTS] = {[SV_KIND] = zx_number(SV_RATIO),
                           [SV_UNIT] = zx_number(6),
                           [SV_VALUE] = zx_number(1)};
    if (ratio) {
      svg_parse_value(s, ratio);
    }
    int align = (int)s[SV_UNIT].number;
    if (align != 1) {
      sx = sy = s[SV_VALUE].number == 2 ? fmax(sx, sy) : fmin(sx, sy);
      geo_translate(m, (w - v[2].number * sx) * ((align - 2) % 3) / 2,
                    (h - v[3].number * sy) * ((align - 2) / 3) / 2, 0);
    }
    double scale[16];
    geo_identity(scale);
    scale[0] = sx;
    scale[5] = sy;
    geo_product(m, m, scale);
    geo_translate(m, -v[0].number, -v[1].number, 0);
  }
}

static void svg_coordinates(ZxRuntime *r, Node *node, Node *stop, int screen,
                            double *m) {
  geo_identity(m);
  for (Node *p = node; p && p != stop && p->html.ns == HTML_NS_SVG; p = parent(p)) {
    double local[16];
    svg_local_matrix(r, p, local);
    geo_product(m, local, m);
    if (svg_tag(p, "svg")) {
      if (!screen && !stop && (p != node || !svg_viewport(p))) {
        break;
      }
      if (screen && !svg_viewport(p)) {
        double x = 0, y = 0;
        element_place(r, p, &x, &y);
        m[12] += x;
        m[13] += y;
      }
    }
  }
}

static int svg_extent(ZxRuntime *r, Node *node, Node *space, double *bounds) {
  cairo_t *cr = svg_outline(r, node);
  if (svg_tag(node, "text tspan textPath")) {
    size_t length;
    cairo_font_extents_t font = {0};
    SvgCharacter *chars = svg_characters(r, node, &length, &font);
    for (size_t i = 0; i < length; i++) {
      double rect[4];
      svg_char_box(chars + i, &font, rect);
      raster.rectangle(cr, rect[0], rect[1], rect[2] - rect[0], rect[3] - rect[1]);
    }
    free(chars);
  }
  double x, y, x2, y2;
  raster.path_extents(cr, &x, &y, &x2, &y2);
  const char *stroke = attribute(node, "stroke");
  if (space && stroke && strcmp(stroke, "none")) {
    double l, t, b, a;
    raster.stroke_extents(cr, &l, &t, &a, &b);
    x = fmin(x, l);
    y = fmin(y, t);
    x2 = fmax(x2, a);
    y2 = fmax(y2, b);
  }
  raster.destroy(cr);
  if (x == x2 && y == y2) {
    return 0;
  }
  if (!space) {
    bounds[0] = x;
    bounds[1] = y;
    bounds[2] = x2;
    bounds[3] = y2;
    return 1;
  }
  double m[16];
  svg_coordinates(r, node, space, 0, m);
  for (int corner = 0; corner < 4; corner++) {
    double u = corner & 1 ? x2 : x, v = corner & 2 ? y2 : y;
    double a = m[0] * u + m[4] * v + m[12], b = m[1] * u + m[5] * v + m[13];
    bounds[0] = corner ? fmin(bounds[0], a) : a;
    bounds[1] = corner ? fmin(bounds[1], b) : b;
    bounds[2] = corner ? fmax(bounds[2], a) : a;
    bounds[3] = corner ? fmax(bounds[3], b) : b;
  }
  return 1;
}

static ZxValue svg_box(ZxRuntime *r, Node *node) {
  double box[4] = {0};
  int found = svg_extent(r, node, NULL, box);
  for (Node *p = first(node); p; p = following(node, p)) {
    if (!svg_tag(p, svg_shapes) && !svg_tag(p, "text image foreignObject")) {
      continue;
    }
    double b[4];
    if (!svg_extent(r, p, node, b)) {
      continue;
    }
    for (int i = 0; i < 4; i++) {
      box[i] = !found ? b[i] : i < 2 ? fmin(box[i], b[i]) : fmax(box[i], b[i]);
    }
    found = 1;
  }
  box[2] -= box[0];
  box[3] -= box[1];
  return geo_make(r, svg_document(r, node->self), GEO_SVG_RECT, box, 1, NULL);
}

static int svg_region_contains(ZxRuntime *r, Node *root, Node *node, double *area,
                               int all) {
  double box[4];
  if (!svg_extent(r, node, root, box)) {
    return 0;
  }
  if (all) {
    return box[0] >= area[0] && box[1] >= area[1] && box[2] <= area[2] &&
           box[3] <= area[3];
  }
  return box[2] > area[0] && box[3] > area[1] && box[0] < area[2] && box[1] < area[3];
}

enum {
  SG_LENGTH,
  SG_AT,
  SG_FILL,
  SG_STROKE,
  SG_BOX,
  SG_CTM,
  SG_SCREEN,
  SG_CHECK_ENCLOSE,
  SG_CHECK_INTERSECT,
  SG_LIST_ENCLOSE,
  SG_LIST_INTERSECT,
  SG_FIND,
  SG_REDRAW,
  SG_SUSPEND,
  SG_RESUME,
  SG_ALL,
  SG_SCALE,
  SG_TRANSLATE
};

static ZxValue svg_graphics_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  int code = (int)args[0].number, op = abs(code);
  ZxValue *call = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  Node *node = zx_userdata_data(call[0], &node_class);
  if (!node || node->html.type != HTML_ELEMENT || node->html.ns != HTML_NS_SVG ||
      (op <= SG_STROKE && !svg_tag(node, svg_shapes)) ||
      (op >= SG_CHECK_ENCLOSE && !svg_tag(node, "svg"))) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  Node *doc = svg_document(r, node->self);
  if (op <= SG_STROKE) {
    double pt[4] = {0}, at = 0;
    if (op == SG_AT) {
      if (!n) {
        dom_exception(r, "TypeError", "Expected a distance");
      }
      at = svg_float(r, call[1]);
    }
    if (op == SG_FILL || op == SG_STROKE) {
      geo_point_init(r, n ? call[1] : zx_void(), pt);
    }
    cairo_t *cr = svg_outline(r, node);
    if (op == SG_FILL || op == SG_STROKE) {
      int hit = op == SG_FILL ? raster.in_fill(cr, pt[0], pt[1])
                              : raster.in_stroke(cr, pt[0], pt[1]);
      raster.destroy(cr);
      return zx_boolean(hit);
    }
    int empty = !raster.has_current_point(cr);
    double distance = svg_along(cr, at, op == SG_AT ? pt : NULL);
    raster.destroy(cr);
    if (op == SG_AT && empty) {
      throw_dom_exception(r, "InvalidStateError", "The path is empty");
    }
    return op == SG_AT ? geo_make(r, doc, GEO_SVG_POINT, pt, 1, NULL)
                       : zx_number((float)distance);
  }
  if (op == SG_BOX) {
    return svg_box(r, node);
  }
  if (op == SG_CTM || op == SG_SCREEN) {
    double m[16];
    svg_coordinates(r, node, NULL, op == SG_SCREEN, m);
    return geo_make(r, doc, GEO_SVG_MATRIX, m, 1, NULL);
  }
  if (op <= SG_LIST_INTERSECT) {
    int list = op >= SG_LIST_ENCLOSE,
        all = op == SG_CHECK_ENCLOSE || op == SG_LIST_ENCLOSE;
    if (n < 2) {
      dom_exception(r, "TypeError", "Expected a rectangle and an element");
    }
    ZxValue element = call[list ? 2 : 1], rect = call[list ? 1 : 2];
    Node *target =
        element.type == ZX_NULL && list ? node : zx_userdata_data(element, &node_class);
    if (!target || target->html.type != HTML_ELEMENT ||
        target->html.ns != HTML_NS_SVG) {
      dom_exception(r, "TypeError", "Expected an SVGElement");
    }
    ZxValue *s = geo_state(r, rect, GEO_SVG_RECT);
    svg_rect_read(webidl_state(r, rect, HOST_GEOMETRY_KEY));
    double area[4];
    for (int i = 0; i < 4; i++) {
      area[i] = s[GEO_DATA + i].number;
    }
    area[2] += area[0];
    area[3] += area[1];
    if (!list) {
      return zx_boolean(svg_region_contains(r, node, target, area, all));
    }
    ZxValue matches = zx_array(r, NULL, 0);
    ZxRoots roots = {r->roots, &matches, 1};
    r->roots = &roots;
    for (Node *p = first(target); p; p = following(target, p)) {
      if (svg_tag(p, svg_shapes) && svg_region_contains(r, node, p, area, all)) {
        push(r, matches, p->self);
      }
    }
    ZxValue result = list_new(r, NODE_LIST, node, FOUND, zx_void(), zx_void(), matches);
    r->roots = roots.parent;
    return result;
  }
  if (op == SG_FIND) {
    if (!n) {
      dom_exception(r, "TypeError", "Expected an element ID");
    }
    char *id = zx_to_utf8(r, zx_text(r, call[1]));
    ZxValue found = find_element(node, id, 1);
    free(id);
    return found;
  }
  ZxValue state = svg_local_state(r, node);
  if (op == SG_SCALE) {
    if (code < 0) {
      if (!n) {
        dom_exception(r, "TypeError", "Expected scale");
      }
      svg_set_scale(r, node, call[1]);
      return zx_void();
    }
    ZxValue scale = field(r, state, "currentScale");
    return scale.type == ZX_NUMBER ? scale : zx_number(1);
  }
  if (op == SG_TRANSLATE) {
    ZxValue point = field(r, state, "currentTranslate");
    if (point.type == ZX_VOID) {
      double p[4] = {0};
      point = geo_make(r, doc, GEO_SVG_POINT, p, 1, NULL);
      put(r, state, "currentTranslate", point);
    }
    return point;
  }
  /* Redraw suspension is deprecated. Layout is computed on demand. */
  if (op == SG_SUSPEND || op == SG_RESUME) {
    if (!n) {
      dom_exception(r, "TypeError", "Expected an unsigned integer");
    }
    webidl_uint32(r, call[1]);
  }
  return op == SG_SUSPEND ? zx_number(1) : zx_void();
}

static void svg_graphics_members(ZxRuntime *r, ZxValue proto, const char *name) {
  static const char *names[] = {"getTotalLength",
                                "getPointAtLength",
                                "isPointInFill",
                                "isPointInStroke",
                                "getBBox",
                                "getCTM",
                                "getScreenCTM",
                                "checkEnclosure",
                                "checkIntersection",
                                "getEnclosureList",
                                "getIntersectionList",
                                "getElementById",
                                "forceRedraw",
                                "suspendRedraw",
                                "unsuspendRedraw",
                                "unsuspendRedrawAll"};
  static const int arities[] = {0, 1, 0, 0, 0, 0, 0, 2, 2, 2, 2, 1, 0, 1, 1, 0};
  int first, last;
  if (!strcmp(name, "SVGGeometryElement")) {
    first = SG_LENGTH;
    last = SG_STROKE;
  } else if (!strcmp(name, "SVGGraphicsElement")) {
    first = SG_BOX;
    last = SG_SCREEN;
  } else if (!strcmp(name, "SVGSVGElement")) {
    first = SG_CHECK_ENCLOSE;
    last = SG_ALL;
    ZxValue desc = own_fields(r);
    put(r, desc, "get",
        receiver_function(r, svg_graphics_call, zx_number(SG_SCALE), "get currentScale",
                          0));
    put(r, desc, "set",
        receiver_function(r, svg_graphics_call, zx_number(-SG_SCALE),
                          "set currentScale", 1));
    put(r, desc, "configurable", zx_boolean(1));
    put(r, desc, "enumerable", zx_boolean(1));
    define_with(r, proto, zx_utf8(r, "currentScale"), desc);
    webidl_getter(r, proto, "currentTranslate", svg_graphics_call, SG_TRANSLATE);
  } else {
    return;
  }
  for (int op = first; op <= last; op++) {
    ZxValue method =
        receiver_function(r, svg_graphics_call, zx_number(op), names[op], arities[op]);
    define_with(r, proto, zx_utf8(r, names[op]), property_of(r, method, 1, 1));
  }
}

static void svg_element_members(ZxRuntime *r, ZxValue type, ZxValue proto,
                                const char *name) {
  svg_graphics_members(r, proto, name);
  svg_time_members(r, proto, name);
  svg_text_members(r, proto, name);
  for (size_t i = 0; i < sizeof svg_enums / sizeof *svg_enums; i++) {
    const SvgEnumeration *entry = svg_enums + i;
    if (!entry->interface || strcmp(entry->interface, name)) {
      continue;
    }
    char keys[256] = "UNKNOWN ";
    size_t at = strlen(keys);
    for (const char *p = entry->words; *p; p++) {
      if (at + 1 >= sizeof keys) {
        zx_error("SVG enumeration names too long");
      }
      keys[at++] = *p == '-' ? '_' : (char)toupper((unsigned char)*p);
    }
    keys[at] = 0;
    svg_constants(r, type, proto, entry->prefix, keys);
  }

  static const struct {
    const char *owner, *method;
    int length;
  } methods[] = {{"SVGFEGaussianBlurElement", "setStdDeviation", 2},
                 {"SVGFEDropShadowElement", "setStdDeviation", 2},
                 {"SVGMarkerElement", "setOrientToAuto", 0},
                 {"SVGMarkerElement", "setOrientToAngle", 1}};

  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    if (strcmp(name, methods[i].owner)) {
      continue;
    }
    ZxValue method = receiver_function(r, svg_element_setter, zx_number(i),
                                       methods[i].method, methods[i].length);
    define_with(r, proto, zx_utf8(r, methods[i].method), property_of(r, method, 1, 1));
  }
}

static void svg_members(ZxRuntime *r, ZxValue type, ZxValue proto, int kind) {
  if (kind >= SV_LENGTH_LIST && kind <= SV_STRING_LIST) {
    svg_list_members(r, proto, kind);
    return;
  }
  const char *fields = "";
  int methods = 0;
  if (kind == SV_LENGTH || kind == SV_ANGLE) {
    fields = "unitType value valueInSpecifiedUnits valueAsString "
             "newValueSpecifiedUnits convertToSpecifiedUnits";
    methods = 5;
    if (kind == SV_LENGTH) {
      svg_constants(r, type, proto, "SVG_LENGTHTYPE_",
                    "UNKNOWN NUMBER PERCENTAGE EMS EXS PX CM MM IN PT PC");
    } else {
      svg_constants(r, type, proto, "SVG_ANGLETYPE_",
                    "UNKNOWN UNSPECIFIED DEG RAD GRAD");
    }
  } else if (kind == SV_RATIO) {
    fields = "align meetOrSlice";
    svg_constants(r, type, proto, "SVG_PRESERVEASPECTRATIO_",
                  "UNKNOWN NONE XMINYMIN XMIDYMIN XMAXYMIN XMINYMID XMIDYMID XMAXYMID "
                  "XMINYMAX XMIDYMAX XMAXYMAX");
    svg_constants(r, type, proto, "SVG_MEETORSLICE_", "UNKNOWN MEET SLICE");
  } else if (kind == SV_TRANSFORM) {
    fields =
        "type angle matrix setMatrix setTranslate setScale setRotate setSkewX setSkewY";
    methods = 4;
    svg_constants(r, type, proto, "SVG_TRANSFORM_",
                  "UNKNOWN MATRIX TRANSLATE SCALE ROTATE SKEWX SKEWY");
  } else if (kind == SV_NUMBER) {
    fields = "value";
  } else if (kind == SV_UNITS) {
    svg_constants(r, type, proto, "SVG_UNIT_TYPE_",
                  "UNKNOWN USERSPACEONUSE OBJECTBOUNDINGBOX");
  } else {
    fields = "baseVal animVal";
  }
  int i = 0;
  for (const char *p = fields; *p;) {
    size_t n = strcspn(p, " ");
    char field_name[48];
    memcpy(field_name, p, n);
    field_name[n] = 0;
    p += n;
    if (*p) {
      p++;
    }
    int slot = kind * 32 + (++i);
    if (methods && i >= methods) {
      int length = kind == SV_TRANSFORM ? (i == 7             ? 3
                                           : i == 5 || i == 6 ? 2
                                                              : 1)
                   : i == 5             ? 2
                                        : 1;
      ZxValue method =
          receiver_function(r, svg_value_member, zx_number(slot), field_name, length);
      define_with(r, proto, zx_utf8(r, field_name), property_of(r, method, 1, 1));
      continue;
    }
    ZxValue desc = own_fields(r);
    char label[64];
    snprintf(label, sizeof label, "get %s", field_name);
    put(r, desc, "get",
        receiver_function(r, svg_value_member, zx_number(slot), label, 0));
    if ((kind >= SV_ANIM_NUMBER && i == 1) || kind == SV_NUMBER || kind == SV_RATIO ||
        ((kind == SV_ANGLE || kind == SV_LENGTH) && i != 1)) {
      label[0] = 's';
      put(r, desc, "set",
          receiver_function(r, svg_value_member, zx_number(-slot), label, 1));
    }
    put(r, desc, "enumerable", zx_boolean(1));
    put(r, desc, "configurable", zx_boolean(1));
    define_with(r, proto, zx_utf8(r, field_name), desc);
  }
}

/* Writing through the live SVGMatrix replaces the transform operation. */
static void svg_geometry_write(ZxRuntime *r, ZxValue state, int kind, int index,
                               ZxValue value) {
  ZxValue *g = state.heap->items, list = zx_void();
  if (kind == GEO_SVG_RECT && state.heap->length > GEO_DATA + 4) {
    if (zx_truth(g[GEO_DATA + 5])) {
      throw_dom_exception(r, "NoModificationAllowedError",
                          "Animated SVG rectangles are read-only");
    }
    svg_rect_read(state);
    g[GEO_DATA + index] = value;
    write_attribute(r, unwrap(g[GEO_DATA + 4]), "viewBox",
                    svg_numeric_text(r, g + GEO_DATA, 4), 0);
    return;
  }
  if (kind == GEO_SVG_MATRIX && state.heap->length > GEO_DATA + 16) {
    ZxValue *s = g[GEO_DATA + 16].heap->items;
    svg_writable(r, s);
    s[SV_UNIT] = zx_number(1);
    s[SV_VALUE] = zx_number(0);
    list = s[SV_LIST];
  } else if (kind == GEO_SVG_POINT && state.heap->length > GEO_DATA + 4) {
    list = g[GEO_DATA + 4];
    if (list.type == ZX_ARRAY) {
      svg_writable(r, list.heap->items);
    }
  }
  g[GEO_DATA + index] = value;
  svg_list_write(r, list);
}
