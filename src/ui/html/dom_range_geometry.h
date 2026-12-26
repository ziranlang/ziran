/* A selected part of a UTF-16 surrogate pair covers the whole glyph. */
static double stop_x(const LayoutBox *box, size_t offset, int end) {
  size_t i = box->stop_start;
  while (i + 1 < box->stop_end && page.stops[i].offset < offset) {
    i++;
  }
  if (!end && i > box->stop_start && page.stops[i].offset > offset) {
    i--;
  }
  return page.stops[i].x;
}

static ZxValue client_rect(ZxRuntime *r, ClientBox box) {
  ZxValue values[] = {zx_number(box.x), zx_number(box.y), zx_number(box.width),
                      zx_number(box.height)};
  return make_rect(r, active_document(r), 1, values);
}

enum { RANGE_RECTS, RANGE_BOUNDS, CARET_RECT };

static ZxValue range_rects(ZxRuntime *r, Boundary a, Boundary b, int mode) {
  Node *doc = tree_root(a.node), *root = range_common(a.node, b.node);
  ZxValue rects = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &rects, 1};
  r->roots = &roots;
  ClientBox bounds = {0};
  int any = 0, area = 0;
  page_open();
  layout(r, doc);
  Node *stop = range_limit(root, b, 1);
  for (Node *n = range_limit(root, a, 0); n && n != stop; n = following(root, n)) {
    int text = n->html.type == HTML_TEXT;
    if (!text && (n->html.type != HTML_ELEMENT || mutation_within(b.node, n) ||
                  (parent(n) != root && !mutation_within(a.node, parent(n)) &&
                   !mutation_within(b.node, parent(n))))) {
      continue;
    }
    if (!box_of(n)) {
      continue;
    }
    for (size_t i = n->box_slot; i < page.box_count && page.boxes[i].node == n; i++) {
      const LayoutBox *box = &page.boxes[i];
      ClientBox part = {box->x, box->y, box->width, box->height};
      if (text) {
        size_t from = n == a.node ? a.offset : 0,
               to = n == b.node ? b.offset : SIZE_MAX;
        if (to < page.stops[box->stop_start].offset ||
            from > page.stops[box->stop_end - 1].offset) {
          continue;
        }
        double left = stop_x(box, from, 0);
        part.x += left;
        part.width = stop_x(box, to, 1) - left;
      }
      transform_box(r, text ? parent(n) : n, &part);
      part.y -= doc->scroll_y;
      if (mode == RANGE_RECTS) {
        push(r, rects, client_rect(r, part));
      }
      if (!any || (!area && part.width && part.height)) {
        bounds = part;
      } else if (part.width && part.height) {
        double right = fmax(bounds.x + bounds.width, part.x + part.width),
               bottom = fmax(bounds.y + bounds.height, part.y + part.height);
        bounds.x = fmin(bounds.x, part.x);
        bounds.y = fmin(bounds.y, part.y);
        bounds.width = right - bounds.x;
        bounds.height = bottom - bounds.y;
      }
      area |= part.width && part.height;
      any = 1;
    }
  }
  page_close();
  ZxValue result = mode == RANGE_RECTS ? list_new(r, RECT_LIST, NULL, FOUND, zx_void(),
                                                  zx_void(), rects)
                   : mode == CARET_RECT && !any ? zx_null()
                                                : client_rect(r, bounds);
  r->roots = roots.parent;
  return result;
}

static ZxValue caret_from_point(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  need_arguments(r, "Document", "caretPositionFromPoint", count, 2);
  Node *doc = unwrap(fn.heap->items[0]);
  double x = finite_number(r, args[0]), y = finite_number(r, args[1]);
  if (x < 0 || y < 0 || x >= viewport_size(r, doc, 1) ||
      y >= viewport_size(r, doc, 0)) {
    return zx_null();
  }
  y += doc->scroll_y;
  page_open();
  ZxValue hits = hit_elements(r, doc, x, y, 0);
  if (!hits.heap->length) {
    page_close();
    return zx_null();
  }
  Node *target = unwrap(hits.heap->items[0]);
  Boundary best = {target, 0};
  double dy = INFINITY, dx = INFINITY;
  for (size_t i = 0; i < page.box_count; i++) {
    const LayoutBox *box = &page.boxes[i];
    Node *n = box->node;
    if (!box->stop_end || !mutation_within(n, target) ||
        !style_is(r, parent(n), "visibility", "visible")) {
      continue;
    }
    ClientBox line = {box->x, box->y, box->width, box->height};
    transform_box(r, parent(n), &line);
    double vertical = fmax(0, fmax(line.y - y, y - line.y - line.height));
    if (vertical > dy) {
      continue;
    }
    for (size_t k = box->stop_start; k < box->stop_end; k++) {
      double pos =
          line.x + (box->width ? line.width * page.stops[k].x / box->width : 0);
      double horizontal = fabs(x - pos);
      if (vertical < dy || horizontal < dx ||
          (horizontal == dx && k > box->stop_start &&
           page.stops[k].x == page.stops[k - 1].x)) {
        best = (Boundary){n, page.stops[k].offset};
        dy = vertical;
        dx = horizontal;
      }
    }
  }
  page_close();
  ZxValue state[] = {best.node->self, zx_number(best.offset)};
  return zx_userdata(r, &list_classes[CARET_POSITION], NULL,
                     zx_native_closure(r, range_access, state, 2));
}
