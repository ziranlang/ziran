/* A selected part of a UTF-16 surrogate pair covers the whole glyph. */
static double stop_x(const TextRun *run, size_t offset, int end) {
  size_t i = run->first;
  while (i < run->last && page.stops[i].offset < offset) {
    i++;
  }
  if (!end && i > run->first && page.stops[i].offset > offset) {
    i--;
  }
  return run_x(run, i);
}

static ZxValue range_rects(ZxRuntime *r, Boundary a, Boundary b, int mode) {
  Node *doc = tree_root(a.node), *root = range_common(a.node, b.node);
  ClientRects result = {.mode = mode, .rects = zx_array(r, NULL, 0)};
  ZxRoots roots = {r->roots, &result.rects, 1};
  r->roots = &roots;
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
    if (!text) {
      element_fragments(r, &result, box_of(n));
      continue;
    }
    size_t from = n == a.node ? a.offset : 0, to = n == b.node ? b.offset : SIZE_MAX;
    for (size_t i = n->box_slot; i < page.box_count && page.boxes[i].node == n; i++) {
      const LayoutBox *box = &page.boxes[i];
      for (size_t k = box->run_start; k < box->run_end; k++) {
        const TextRun *run = &page.runs[k];
        size_t start = page.stops[run->first].offset,
               end = page.stops[run->last].offset;
        if (to < start || from > end ||
            (from != to &&
             ((to == start && start != page.stops[box->stop_start].offset) ||
              (from == end && end != page.stops[box->stop_end - 1].offset)))) {
          continue;
        }
        double x1 = stop_x(run, from, 0), x2 = stop_x(run, to, 1);
        add_rect(
            r, &result, parent(n),
            (ClientBox){box->x + fmin(x1, x2), box->y, fabs(x2 - x1), box->height});
      }
    }
  }
  page_close();
  ZxValue value = finish_rects(r, &result);
  r->roots = roots.parent;
  return value;
}

/* The legacy Range API takes optional signed WebIDL longs. */
static double range_coordinate(ZxRuntime *r, ZxValue value) {
  double n = collection_index(r, value);
  return n >= 2147483648.0 ? n - 4294967296.0 : n;
}

static ZxValue caret_from_point(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  int range = zx_truth(fn.heap->items[1]);
  double x, y;
  if (range) {
    x = count ? range_coordinate(r, args[0]) : 0;
    y = count > 1 ? range_coordinate(r, args[1]) : 0;
  } else {
    const char *name = "caretPositionFromPoint";
    need_arguments(r, "Document", name, count, 2);
    x = hit_coordinate(r, args[0], name, 1);
    y = hit_coordinate(r, args[1], name, 1);
  }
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
    int rtl = text_rtl(r, parent(n));
    for (size_t j = box->run_start; j < box->run_end; j++) {
      const TextRun *run = &page.runs[j];
      for (size_t k = run->first; k <= run->last; k++) {
        double pos =
            line.x + (box->width ? line.width * run_x(run, k) / box->width : 0);
        double horizontal = fabs(x - pos);
        if (vertical < dy || horizontal < dx ||
            (horizontal == dx && k > run->first &&
             page.stops[k].x == page.stops[k - 1].x)) {
          /* At a directional boundary the two runs share a screen
           * coordinate. Resolve its offset in the paragraph direction. */
          size_t stop = k;
          if (run->rtl != rtl) {
            if (k == run->first) {
              stop = run->last;
            } else if (k == run->last) {
              stop = run->first;
            }
          }
          best = (Boundary){n, page.stops[stop].offset};
          dy = vertical;
          dx = horizontal;
        }
      }
    }
  }
  page_close();
  if (range) {
    return make_range(r, best, best);
  }
  ZxValue state[] = {best.node->self, zx_number(best.offset)};
  return zx_userdata(r, &list_classes[CARET_POSITION], NULL,
                     zx_native_closure(r, range_access, state, 2));
}
