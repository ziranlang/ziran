/* Where the elements of a page without a display are: blocks with margins that
 * collapse, lines of words, floats, tables, positioned boxes, flex containers and
 * grids. */

enum { TOP, RIGHT, BOTTOM, LEFT };

/* A block container while its contents are placed. X and Y are those of the contents,
 * the other places are relative to them. */
typedef struct {
  Node *node;
  double x, y, width, height;
  double run, up, down, tall; /* the current line: its length, how far it reaches above
                                 and below the baseline, and boxes without one */
  double top, left;           /* where the line is */
  double widest, margin;      /* the margin below the last block */
  double baseline;            /* of the last line */
  size_t first;               /* the first box of the line */
  int begun, open, wraps, align, rtl;
  double space;
  size_t pending_space; /* one plus the box owning a space between nodes */
} Flow;

static size_t lay_out(ZxRuntime *, Node *, double, double, double, double, int,
                      unsigned);

static void computed_text(ZxRuntime *, Node *, const char *, const char *,
                          char[CSS_VALUE]);

static double or_zero(double value) {
  return isfinite(value) ? value : 0;
}

/* Browsers count in 1/64 of a pixel. */
static double unit(double value) {
  return trunc(value * 64) / 64;
}

/* The value of a property as the element has it, or its initial one. */
static void style_value(ZxRuntime *r, Node *node, const char *key,
                        char value[CSS_VALUE]) {
  cascaded_style(r, node, NULL, key, value);
  if (!*value) {
    snprintf(value, CSS_VALUE, "%s", computed_initial(key));
  }
}

static int style_is(ZxRuntime *r, Node *node, const char *key, const char *words) {
  char value[CSS_VALUE];
  style_value(r, node, key, value);
  return token_in(words, value);
}

static double style_length(ZxRuntime *r, Node *node, const char *key, double base) {
  char value[CSS_VALUE];
  style_value(r, node, key, value);
  return unit(used_length(r, node, value, base));
}

static void display_of(ZxRuntime *r, Node *node, char display[CSS_VALUE]) {
  cascaded_style(r, node, NULL, "display", display);
  if (!*display) {
    strcpy(display, default_display(node));
  }
}

static int is_block(const char *display) {
  return token_in("block table flex grid list-item flow-root table-row table-row-group "
                  "table-header-group table-footer-group table-caption",
                  display);
}

static double above_zero(double value, double other) {
  return isfinite(value) ? fmax(0, value) : other;
}

static void read_edges(ZxRuntime *r, Node *node, LayoutBox *box, double base) {
  static const char *const sides[] = {"top", "right", "bottom", "left"};
  char key[64];
  for (int i = 0; i < 4; i++) {
    snprintf(key, sizeof key, "margin-%s", sides[i]);
    box->margin[i] = style_length(r, node, key, base);
    snprintf(key, sizeof key, "padding-%s", sides[i]);
    box->padding[i] = above_zero(style_length(r, node, key, base), 0);
    snprintf(key, sizeof key, "border-%s-style", sides[i]);
    box->border[i] = 0;
    if (!style_is(r, node, key, "none hidden")) {
      snprintf(key, sizeof key, "border-%s-width", sides[i]);
      box->border[i] = floor(style_length(r, node, key, base));
    }
  }
}

static double edges(const LayoutBox *box, int horizontal) {
  int a = horizontal ? LEFT : TOP, b = horizontal ? RIGHT : BOTTOM;
  return box->border[a] + box->border[b] + box->padding[a] + box->padding[b];
}

static double margins(const LayoutBox *box, int horizontal) {
  return or_zero(box->margin[horizontal ? LEFT : TOP]) +
         or_zero(box->margin[horizontal ? RIGHT : BOTTOM]);
}

/* The children that a page shows: those of the shadow tree instead of the element's
 * own, and what a slot is given, or else what is in it, in the place of the slot. */
static int page_slot(Node *node) {
  return element_in(node, "slot") && tree_root(node)->shadow_host.type == ZX_USERDATA;
}

/* What follows NODE, which can be a slot. */
static Node *shown_step(Node *node) {
  while (node) {
    Node *slot = assigned_slot(node);
    if (slot) {
      ZxValue list = slot->assigned_nodes;
      size_t i = 0, count = slot_count(list);
      while (i < count && list.heap->items[i].heap != node->self.heap) {
        i++;
      }
      if (i + 1 < count) {
        return unwrap(list.heap->items[i + 1]);
      }
      node = slot;
      continue;
    }
    if (next(node)) {
      return next(node);
    }
    node = parent(node) && page_slot(parent(node)) ? parent(node) : NULL;
  }
  return NULL;
}

static Node *shown_enter(Node *node) {
  while (node && page_slot(node)) {
    Node *within = slot_count(node->assigned_nodes)
                       ? unwrap(node->assigned_nodes.heap->items[0])
                       : first(node);
    node = within ? within : shown_step(node);
  }
  return node;
}

static Node *shown_first(Node *node) {
  return shown_enter(
      first(node->shadow.type == ZX_USERDATA ? unwrap(node->shadow) : node));
}

static Node *shown_next(Node *node) {
  return shown_enter(shown_step(node));
}

static int replaced(Node *node) {
  return element_in(node, "button canvas embed iframe img input meter object progress "
                          "select textarea video");
}

/* The width or height within the border that styles give, or NAN. */
static double given_size(ZxRuntime *r, Node *node, const LayoutBox *box, int horizontal,
                         double base) {
  static const char *const names[2][3] = {{"height", "min-height", "max-height"},
                                          {"width", "min-width", "max-width"}};
  double around = edges(box, horizontal),
         size = style_length(r, node, names[horizontal][0], base);
  int whole = style_is(r, node, "box-sizing", "border-box");
  if (!isfinite(size) && (replaced(node) || element_in(node, "td th table"))) {
    size = own_size(r, node, horizontal, base);
    if (isfinite(size) && element_in(node, "button input select textarea")) {
      whole = 1; /* The size of a control has its border and padding. */
    }
  }
  if (isfinite(size)) {
    size = fmax(size, 0) + (whole ? 0 : around);
  }
  return isfinite(size) ? fmax(size, around) : size;
}

static double limit_size(ZxRuntime *r, Node *node, const LayoutBox *box, int horizontal,
                         double base, double size) {
  double around =
             style_is(r, node, "box-sizing", "border-box") ? 0 : edges(box, horizontal),
         most = style_length(r, node, horizontal ? "max-width" : "max-height", base),
         least = style_length(r, node, horizontal ? "min-width" : "min-height", base);
  size = isfinite(most) ? fmin(size, fmax(0, most) + around) : size;
  return fmax(isfinite(least) ? fmax(size, least + around) : size,
              edges(box, horizontal));
}

static double text_line(ZxRuntime *r, Node *node) {
  char value[CSS_VALUE], *unit;
  double size = font_size_of(r, node, NULL);
  style_value(r, node, "line-height", value);
  double number = ascii_strtod(value, &unit);
  if (unit != value && !*unit) {
    return number * size;
  }
  double height = used_length(r, node, value, size);
  return isfinite(height) ? height : round(size * 1.125);
}

/* How far a line of text reaches above and below its baseline. */
static void text_reach(ZxRuntime *r, Node *node, double *up, double *down) {
  double size = font_size_of(r, node, NULL), above = round(size * 0.891),
         below = round(size * 0.216), line = text_line(r, node);
  *up = above + floor((line - above - below) / 2);
  *down = line - *up;
}

static LayoutBox *box_of(Node *node) {
  size_t slot = node->box_slot;
  return slot < page.box_count && page.boxes[slot].node == node ? &page.boxes[slot]
                                                                : NULL;
}

static void shift_boxes(size_t from, size_t to, double x, double y) {
  for (size_t i = from; i < to; i++) {
    page.boxes[i].x += x;
    page.boxes[i].y += y;
  }
}

#include "dom_bidi.h"

/* Puts the boxes of the line on its baseline, or where they want to be. */
static void align_line(const Flow *flow, double height) {
  double offset = flow->align ? fmax(0, flow->width - flow->run) * flow->align / 2 : 0;
  for (size_t i = flow->first; i < page.box_count;) {
    LayoutBox *box = &page.boxes[i];
    double size = box->height + margins(box, 0), down = flow->up - box->above;
    switch (box->line) {
    case LINE_TEXT:
      box->y += down;
      box->x += offset;
      i++;
      continue;
    case LINE_TOP:
      down = 0;
      break;
    case LINE_BOTTOM:
      down = height - size;
      break;
    case LINE_BASE:
      break;
    case LINE_OPEN: /* an element that goes on in the next line */
      box->y = down;
      i++;
      continue;
    default:
      i = box->last > i ? box->last : i + 1;
      continue;
    }
    size_t last = box->last > i ? box->last : i + 1;
    shift_boxes(i, last, offset, down);
    i = last;
  }
}

static void end_line(Flow *flow) {
  double height = fmax(flow->up + flow->down, flow->tall);
  if (flow->run > 0 || height > 0) {
    bidi_line(flow);
    align_line(flow, height);
    flow->widest = fmax(flow->widest, flow->left + flow->run);
    flow->baseline = flow->top + flow->up;
    flow->top += height;
  }
  flow->run = flow->up = flow->down = flow->tall = flow->left = 0;
  flow->space = 0;
  flow->pending_space = 0;
  flow->first = page.box_count;
}

static double collapse(double a, double b) {
  return fmax(fmax(a, b), 0) + fmin(fmin(a, b), 0);
}

/* How much of the width floats leave at the place Y of the document. */
static double float_room(const Flow *flow, double y, double *left) {
  double from = flow->x, to = flow->x + flow->width;
  if (y < page.floats.left_until) {
    from = fmax(from, page.floats.left);
  }
  if (y < page.floats.right_until) {
    to = fmin(to, page.floats.right);
  }
  *left = from - flow->x;
  return fmax(0, to - from);
}

/* Makes room for something in the line, or in the next one. */
static void in_line(ZxRuntime *r, Flow *flow, double width, double up, double down,
                    int breaks) {
  if (!flow->begun || flow->margin) {
    flow->top += flow->begun ? flow->margin : 0;
    flow->margin = 0;
    flow->begun = 1;
  }
  double left, room = float_room(flow, flow->y + flow->top, &left);
  if (breaks && flow->wraps && flow->run > 0 && flow->run + width > room + 0.01) {
    end_line(flow);
    room = float_room(flow, flow->y + flow->top, &left);
  }
  if (flow->run == 0 && flow->up + flow->down == 0) {
    text_reach(r, flow->node, &flow->up, &flow->down);
    flow->left = left;
    while (width > room && room < flow->width) { /* below the floats */
      double y = flow->y + flow->top, next = INFINITY;
      next = y < page.floats.left_until ? page.floats.left_until : next;
      next = y < page.floats.right_until ? fmin(next, page.floats.right_until) : next;
      if (!isfinite(next)) {
        break;
      }
      flow->top = next - flow->y;
      room = float_room(flow, next, &left);
      flow->left = left;
    }
  }
  flow->run += width;
  flow->up = fmax(flow->up, up);
  flow->down = fmax(flow->down, down);
}

static double advance_text(cairo_t *cr, const char *str) {
  cairo_text_extents_t ext;
  raster.text_extents(cr, str, &ext);
  if (raster.status(cr) != CAIRO_STATUS_SUCCESS) {
    page_error("cannot measure DOM text");
  }
  return ext.x_advance;
}

static void text_stop(size_t offset, double x) {
  page.stops =
      page_grow(page.stops, page.stop_count, &page.stop_room, sizeof *page.stops);
  page.stops[page.stop_count++] = (struct TextStop){offset, x, ' '};
}

#include "dom_shape.h"

/* A space at the end of a Text node only becomes visible if the following
 * content fits on this line. Keep its origin and offsets in the source node. */
static void finish_space(Flow *flow, double width) {
  if (flow->pending_space) {
    LayoutBox *box = &page.boxes[flow->pending_space - 1];
    box->line = LINE_TEXT;
    box->width += width;
    box->stop_end = box->stop_end ? box->stop_end + 1 : box->stop_start + 2;
    flow->pending_space = 0;
  }
}

static size_t text_box(Node *text, Flow *flow, const cairo_font_extents_t *font,
                       double x, size_t start) {
  page.boxes =
      page_grow(page.boxes, page.box_count, &page.box_room, sizeof *page.boxes);
  size_t slot = page.box_count++;
  if (!slot || page.boxes[slot - 1].node != text) {
    text->box_slot = slot;
  }
  page.boxes[slot] = (LayoutBox){.node = text,
                                 .x = x,
                                 .y = flow->y + flow->top,
                                 .height = round(font->ascent) + round(font->descent),
                                 .above = round(font->ascent),
                                 .line = LINE_TEXT,
                                 .inline_level = 1,
                                 .last = slot + 1,
                                 .stop_start = start};
  return slot;
}

/* Keep one box per line of a Text node. Its stops move with that box through
 * baseline alignment, centering, scrolling and ancestor placement. */
static void flow_text(ZxRuntime *r, Node *text, Node *node, Flow *flow) {
  char space[CSS_VALUE];
  double up, down;
  text_reach(r, node, &up, &down);
  style_value(r, node, "white-space-collapse", space);
  int keeps = token_in("preserve break-spaces", space);
  int lines = keeps || !strcmp(space, "preserve-breaks"), wraps = flow->wraps;
  cairo_t *cr = text_font(r, node, NULL, 1);
  if (!cr) {
    return;
  }
  cairo_font_extents_t font;
  raster.font_extents(cr, &font);
  double blank_width = advance_text(cr, " ");
  flow->wraps = style_is(r, node, "text-wrap-mode", "wrap");
  hb_font_t *font_face = shape_font(cr, font_size_of(r, node, NULL));
  ZxValue value = text_content(r, text);
  ZxRoots roots = {r->roots, &value, 1};
  r->roots = &roots;
  const uint16_t *units = value.heap->text;
  size_t end = value.heap->length, offset = 0, slot = SIZE_MAX;
  size_t space_start = SIZE_MAX;
  while (offset < end) {
    if (units[offset] == '\n' && lines) {
      in_line(r, flow, 0, up, down, 0);
      end_line(flow);
      offset++;
      continue;
    }
    if ((units[offset] < 128 && css_blank(units[offset])) && !keeps) {
      if (flow->run > 0 && !flow->space) {
        space_start = offset;
        flow->space = blank_width;
      }
      offset++;
      continue;
    }
    int blank = (units[offset] < 128 && css_blank(units[offset]));
    size_t first_stop = page.stop_count;
    double width = 0, before = flow->space;
    /* Only the first collapsed space advances. Retain the other DOM
     * boundaries at the same coordinate, including offsets inside a run. */
    if (before && slot != SIZE_MAX && slot >= flow->first) {
      size_t prior = page.stops[first_stop - 1].offset;
      if (prior + 1 < offset) {
        text_stop(prior + 1, 0);
      }
    }
    int leading =
        before && space_start != SIZE_MAX && (slot == SIZE_MAX || slot < flow->first);
    if (leading) {
      text_stop(space_start, -before);
    }
    space_start = SIZE_MAX;
    size_t word_start = page.stop_count;
    text_stop(offset, 0);
    size_t start = offset;
    do {
      offset++;
    } while (offset < end &&
             (units[offset] < 128 && css_blank(units[offset])) == blank &&
             units[offset] != '\n');
    width = shape_word(font_face, units, start, offset, 1);
    flow->space = 0;
    double top = flow->top;
    in_line(r, flow, before + width, up, down, 1);
    if (flow->top != top) {
      flow->run -= before;
      first_stop = word_start;
      leading = 0;
    }
    finish_space(flow, before);
    double x = flow->x + flow->left + flow->run - width;
    if (slot == SIZE_MAX || slot < flow->first) {
      slot = text_box(text, flow, &font, x - (leading ? before : 0), first_stop);
    }
    LayoutBox *box = &page.boxes[slot];
    for (size_t i = first_stop; i < page.stop_count; i++) {
      page.stops[i].x += x - box->x;
    }
    box->stop_end = page.stop_count;
    box->width = x + width - box->x;
  }
  if (flow->space && space_start != SIZE_MAX) {
    if (slot == SIZE_MAX || slot < flow->first) {
      slot = text_box(text, flow, &font, flow->x + flow->left + flow->run,
                      page.stop_count);
      page.boxes[slot].line = LINE_NONE;
      text_stop(space_start, 0);
    }
    text_stop(space_start + 1, page.boxes[slot].width + flow->space);
    flow->pending_space = slot + 1;
  }
  raster.destroy(cr);
  flow->wraps = wraps;
  shaper.font_destroy(font_face);
  r->roots = roots.parent;
}

/* Remembers a box that its container places after everything else. */
static void place_later(Node *node, double x, double y) {
  for (size_t i = page.later_count; i--;) {
    if (page.later[i].node == node) {
      page.later[i] = (struct Later){node, x, y};
      return;
    }
  }
  page.later =
      page_grow(page.later, page.later_count, &page.later_room, sizeof *page.later);
  page.later[page.later_count++] = (struct Later){node, x, y};
}

static double top_margin(ZxRuntime *r, Node *node, double base, unsigned depth) {
  LayoutBox box;
  read_edges(r, node, &box, base);
  double margin = or_zero(box.margin[TOP]);
  char display[CSS_VALUE];
  display_of(r, node, display);
  if (box.border[TOP] || box.padding[TOP] || depth > 64 ||
      !token_in("block list-item", display) ||
      !style_is(r, node, "overflow-x", "visible")) {
    return margin;
  }
  for (Node *child = shown_first(node); child; child = shown_next(child)) {
    if (child->html.type == HTML_TEXT) {
      if (collapsed_text(r, child).heap->length &&
          strspn(child->html.data, " \t\r\n\f") < child->html.data_length) {
        break;
      }
      continue;
    }
    if (child->html.type != HTML_ELEMENT) {
      continue;
    }
    display_of(r, child, display);
    if (!strcmp(display, "none") || !style_is(r, child, "float", "none") ||
        style_is(r, child, "position", "absolute fixed")) {
      continue;
    }
    if (is_block(display)) {
      margin = collapse(margin, top_margin(r, child, base, depth + 1));
    }
    break;
  }
  return margin;
}

static void flow_children(ZxRuntime *r, Node *node, Flow *flow, unsigned depth);

/* Where the floats end that NODE has to be below of. */
static double float_end(ZxRuntime *r, Node *node) {
  double end = -INFINITY;
  if (style_is(r, node, "clear", "left both inline-start")) {
    end = page.floats.left_until;
  }
  if (style_is(r, node, "clear", "right both inline-end")) {
    end = fmax(end, page.floats.right_until);
  }
  return end;
}

static void flow_block(ZxRuntime *r, Node *node, Flow *flow, unsigned depth) {
  end_line(flow);
  double above = top_margin(r, node, flow->width, 0);
  double gap = collapse(flow->margin, above);
  int through = !flow->begun && flow->open;
  double top = flow->top + (through ? 0 : gap);
  double clear = float_end(r, node);
  if (flow->y + top < clear) {
    top = clear - flow->y;
    through = 0;
  }
  double left = 0, room = flow->width;
  char display[CSS_VALUE];
  display_of(r, node, display);
  if (!token_in("block list-item", display) ||
      !style_is(r, node, "overflow-x", "visible")) { /* It stays beside floats. */
    room = float_room(flow, flow->y + top, &left);
  }
  size_t slot =
      lay_out(r, node, flow->x + left, flow->y + top, room, flow->height, 0, depth);
  const LayoutBox *box = &page.boxes[slot];
  flow->widest = fmax(flow->widest, box->width + margins(box, 1));
  if (box->height || edges(box, 0)) {
    flow->top = top + box->height;
    flow->margin = box->after;
    flow->begun = 1;
  } else {
    flow->margin = through ? 0 : collapse(gap, box->after);
  }
  if (isfinite(box->baseline)) {
    flow->baseline = box->y - flow->y + box->baseline;
  }
  flow->first = page.box_count;
}

/* Places a float at the left or right of what is free. */
static void flow_float(ZxRuntime *r, Node *node, Flow *flow, unsigned depth) {
  double y = flow->y + flow->top + (flow->begun ? flow->margin : 0);
  size_t first = flow->first;
  size_t slot = lay_out(r, node, 0, 0, flow->width, flow->height, 1, depth);
  LayoutBox box = page.boxes[slot];
  double width = box.width + margins(&box, 1), left;
  y = fmax(fmax(y, page.floats.top), float_end(r, node));
  if (flow->run > 0 && flow->run + width > float_room(flow, y, &left)) {
    y += fmax(flow->up + flow->down, flow->tall);
  }
  while (width > float_room(flow, y, &left)) {
    double next = INFINITY;
    next = y < page.floats.left_until ? page.floats.left_until : next;
    next = y < page.floats.right_until ? fmin(next, page.floats.right_until) : next;
    if (!isfinite(next)) {
      break;
    }
    y = next;
  }
  double room = float_room(flow, y, &left), end = y + box.height + margins(&box, 0);
  int right = style_is(r, node, "float", "right inline-end");
  double x = flow->x + left + (right ? room - width : 0);
  page.floats.top = y;
  if (right) {
    page.floats.right = x;
    page.floats.right_until = end;
  } else {
    page.floats.left = x + width;
    page.floats.left_until = end;
  }
  page.floats.end = fmax(page.floats.end, end);
  shift_boxes(slot, page.box_count, x, y + box.margin[TOP]);
  if (y <= flow->y + flow->top) { /* The words before it move on. */
    flow->left += right ? 0 : width;
  }
  flow->widest = fmax(flow->widest, left + width);
  flow->first = flow->run > 0 ? first : page.box_count;
}

static void flow_inline(ZxRuntime *r, Node *node, Flow *flow, unsigned depth) {
  size_t slot = new_box(r, node);
  page.boxes[slot].line = LINE_OPEN;
  read_edges(r, node, &page.boxes[slot], flow->width);
  LayoutBox box = page.boxes[slot];
  double left = or_zero(box.margin[LEFT]), right = or_zero(box.margin[RIGHT]);
  double size = font_size_of(r, node, NULL), above = round(size * 0.891),
         below = round(size * 0.216), up, down;
  text_reach(r, node, &up, &down);
  if (shown_first(node) || edges(&box, 1)) {
    in_line(r, flow, left + box.border[LEFT] + box.padding[LEFT], up, down, 0);
  }
  double top = flow->top,
         start = flow->run - box.border[LEFT] - box.padding[LEFT] + flow->space;
  page.boxes[slot].above = above + box.border[TOP] + box.padding[TOP];
  flow_children(r, node, flow, depth);
  if (right + box.border[RIGHT] + box.padding[RIGHT]) {
    in_line(r, flow, box.border[RIGHT] + box.padding[RIGHT] + right, up, down, 0);
  }
  LayoutBox *made = &page.boxes[slot];
  int several = flow->top > top;
  made->inline_level = 1;
  made->line = several ? LINE_NONE : LINE_TEXT;
  made->x = flow->x + (several ? 0 : flow->left + start);
  made->y = flow->y + top + (several ? made->y : 0);
  made->width = several ? flow->widest : fmax(0, flow->run - right - start);
  made->height = above + below + edges(&box, 0) + flow->top - top;
  if (!shown_first(node) && !edges(&box, 1)) {
    made->height = 0;
    made->width = 0;
  }
  made->last = page.box_count;
}

/* Puts a box of NODE that is as wide as it needs to be into the line. */
static void flow_box(ZxRuntime *r, Node *child, Node *node, Flow *flow,
                     unsigned depth) {
  size_t slot = lay_out(r, child, 0, 0, flow->width, flow->height, 1, depth);
  LayoutBox box = page.boxes[slot];
  double space = flow->space;
  double width = box.width + margins(&box, 1), height = box.height + margins(&box, 0);
  double above = isfinite(box.baseline) && style_is(r, child, "overflow-x", "visible")
                     ? box.margin[TOP] + box.baseline
                     : height;
  char align[CSS_VALUE];
  style_value(r, child, "vertical-align", align);
  double size = font_size_of(r, node, NULL);
  int line = LINE_BASE;
  if (!strcmp(align, "top")) {
    line = LINE_TOP;
  } else if (!strcmp(align, "bottom")) {
    line = LINE_BOTTOM;
  } else if (!strcmp(align, "middle")) {
    above = height / 2 + size * 0.225;
  } else if (!strcmp(align, "text-top")) {
    above = round(size * 0.891);
  } else if (!strcmp(align, "text-bottom")) {
    above = height - round(size * 0.216);
  } else if (!strcmp(align, "sub") || !strcmp(align, "super")) {
    above += *(align + 2) == 'b' ? -size / 5 : size / 3;
  } else if (strcmp(align, "baseline")) {
    above += or_zero(used_length(r, child, align, text_line(r, child)));
  }
  double top = flow->top;
  size_t count = page.box_count;
  flow->space = 0;
  page.box_count = slot; /* The line before ends without this box. */
  in_line(r, flow, space + width, line == LINE_BASE ? above : 0,
          line == LINE_BASE ? height - above : 0, 1);
  page.box_count = count;
  finish_space(flow, space);
  flow->tall = fmax(flow->tall, line == LINE_BASE ? 0 : height);
  flow->run -= flow->top != top && flow->run >= space + width ? space : 0;
  shift_boxes(slot, count, flow->x + flow->left + flow->run - width,
              flow->y + flow->top + box.margin[TOP]);
  page.boxes[slot].line = line;
  page.boxes[slot].above = above;
}

static void flow_children(ZxRuntime *r, Node *node, Flow *flow, unsigned depth) {
  char display[CSS_VALUE];
  for (Node *child = shown_first(node); child; child = shown_next(child)) {
    if (child->html.type == HTML_TEXT) {
      flow_text(r, child, node, flow);
      continue;
    }
    if (child->html.type != HTML_ELEMENT) {
      continue;
    }
    display_of(r, child, display);
    if (!strcmp(display, "none")) {
      continue;
    }
    if (element_in(child, "br")) {
      double up, down;
      text_reach(r, node, &up, &down);
      new_box(r, child);
      LayoutBox *box = &page.boxes[page.box_count - 1];
      in_line(r, flow, 0, up, down, 0);
      box->x = flow->x + flow->left + flow->run;
      box->y = flow->y + flow->top;
      box->above = round(font_size_of(r, node, NULL) * 0.891);
      box->height = box->above + round(font_size_of(r, node, NULL) * 0.216);
      box->line = LINE_TEXT;
      box->inline_level = 1;
      box->last = page.box_count;
      end_line(flow);
      double clear = float_end(r, child);
      flow->top = flow->y + flow->top < clear ? clear - flow->y : flow->top;
    } else if (style_is(r, child, "position", "absolute fixed")) {
      place_later(child, flow->x + flow->left + flow->run,
                  flow->y + flow->top + (flow->begun ? flow->margin : 0));
    } else if (!strcmp(display, "contents")) {
      flow_children(r, child, flow, depth + 1);
    } else if (!style_is(r, child, "float", "none")) {
      flow_float(r, child, flow, depth + 1);
    } else if (is_block(display)) {
      flow_block(r, child, flow, depth + 1);
    } else if (!strcmp(display, "inline") && !replaced(child)) {
      flow_inline(r, child, flow, depth + 1);
    } else {
      flow_box(r, child, node, flow, depth + 1);
    }
  }
}

/* The length of a text, or with LEAST of its longest word. */
static double text_width(ZxRuntime *r, Node *text, Node *node, int least) {
  ZxValue words = collapsed_text(r, text);
  cairo_t *cr = text_font(r, node, NULL, 1);
  if (!cr) {
    return 0;
  }
  hb_font_t *face = shape_font(cr, font_size_of(r, node, NULL));
  double longest = 0;
  int split = least && !style_is(r, node, "text-wrap-mode", "nowrap");
  size_t start = 0;
  for (size_t i = 0; i <= words.heap->length; i++) {
    if (i == words.heap->length || (split && words.heap->text[i] == ' ')) {
      longest = fmax(longest, shape_word(face, words.heap->text, start, i, 0));
      start = i + 1;
    }
  }
  shaper.font_destroy(face);
  raster.destroy(cr);
  return longest;
}

static double table_width(ZxRuntime *, Node *, double, unsigned);

/* The width that NODE takes without breaks, or with LEAST with all of them, with its
 * edges. LEAST is 2 to look at what is in it even if it has a width. */
static double natural_width(ZxRuntime *r, Node *node, double base, int least,
                            unsigned depth) {
  LayoutBox box;
  read_edges(r, node, &box, base);
  double given = least == 2 ? NAN : given_size(r, node, &box, 1, base);
  if (isfinite(given) || depth > 64) {
    return or_zero(given);
  }
  char display[CSS_VALUE];
  display_of(r, node, display);
  if (token_in("table inline-table", display)) {
    return table_width(r, node, base, depth) + edges(&box, 1);
  }
  int flex = token_in("flex inline-flex", display) &&
             !style_is(r, node, "flex-direction", "column column-reverse");
  int breaks = least && (!flex || !style_is(r, node, "flex-wrap", "nowrap"));
  double run = 0, widest = 0,
         gap = flex ? above_zero(style_length(r, node, "column-gap", 0), 0) : 0;
  for (Node *child = shown_first(node); child; child = shown_next(child)) {
    if (child->html.type == HTML_TEXT) {
      double width = text_width(r, child, node, least);
      widest = breaks ? fmax(widest, width) : widest;
      run += breaks ? 0 : width;
      continue;
    }
    if (child->html.type != HTML_ELEMENT) {
      continue;
    }
    display_of(r, child, display);
    if (!strcmp(display, "none") || style_is(r, child, "position", "absolute fixed")) {
      continue;
    }
    LayoutBox inner;
    read_edges(r, child, &inner, base);
    double width =
        natural_width(r, child, base, least != 0, depth + 1) + margins(&inner, 1);
    if (breaks || (is_block(display) && !flex) || element_in(child, "br")) {
      widest = fmax(widest, fmax(run, width));
      run = 0;
    } else {
      run += width + (run ? gap : 0);
    }
  }
  double width = fmax(widest, run) + edges(&box, 1);
  return limit_size(r, node, &box, 1, base, width);
}

#include "dom_layout_boxes.h"

/* The height that aspect-ratio gives a box of a known width, or NAN. */
static double ratio_height(ZxRuntime *r, Node *node, const LayoutBox *box) {
  char value[CSS_VALUE], *end;
  style_value(r, node, "aspect-ratio", value);
  double wide = ascii_strtod(value, &end), high = 1;
  if (end == value) {
    return NAN;
  }
  end += strspn(end, " ");
  high = *end == '/' ? ascii_strtod(end + 1, NULL) : 1;
  if (wide <= 0 || high <= 0) {
    return NAN;
  }
  int whole = style_is(r, node, "box-sizing", "border-box");
  double width = box->width - (whole ? 0 : edges(box, 1));
  return unit(width * high / wide) + (whole ? 0 : edges(box, 0));
}

/* Lays out NODE with its contents. X and Y are where its margin box starts from the
 * left and its border box from the top. SHRINKS says that it is only as wide as it
 * needs to be. Returns the number of its box. */
static size_t lay_out(ZxRuntime *r, Node *node, double x, double y, double available,
                      double height, int shrinks, unsigned depth) {
  if (depth > 256) {
    page_error("geometry nesting limit exceeded");
  }
  double forced[] = {page.forced[0], page.forced[1]};
  page.forced[0] = page.forced[1] = NAN;
  size_t slot = new_box(r, node);
  LayoutBox box = page.boxes[slot];
  read_edges(r, node, &box, available);
  double auto_height = given_size(r, node, &box, 0, height);
  box.width = isfinite(forced[0]) ? forced[0] : given_size(r, node, &box, 1, available);
  if (!isfinite(box.width)) {
    double most = fmax(0, available - margins(&box, 1));
    box.width = shrinks || element_in(node, "table")
                    ? fmin(natural_width(r, node, available, 0, 0),
                           fmax(most, element_in(node, "table")
                                          ? 0
                                          : natural_width(r, node, available, 1, 0)))
                    : most;
  }
  if (!isfinite(forced[0])) {
    box.width = limit_size(r, node, &box, 1, available, box.width);
  }
  double rest = available - box.width - margins(&box, 1);
  if (!shrinks && rest > 0) { /* Automatic margins share what is left. */
    double left = isfinite(box.margin[LEFT]) ? 0 : 1,
           right = isfinite(box.margin[RIGHT]) ? 0 : 1;
    box.margin[LEFT] = left ? rest / (left + right) : box.margin[LEFT];
    box.margin[RIGHT] = right ? rest / (left + right) : box.margin[RIGHT];
  }
  for (int i = 0; i < 4; i++) {
    box.margin[i] = isfinite(box.margin[i]) ? box.margin[i] : 0;
  }
  if (isfinite(forced[1])) {
    auto_height = forced[1];
  }
  box.x = x + box.margin[LEFT];
  box.y = y;
  char display[CSS_VALUE], align[CSS_VALUE];
  display_of(r, node, display);
  style_value(r, node, "text-align", align);
  int rtl = text_rtl(r, node);
  double around = edges(&box, 0);
  Flow flow = {.x = box.x + box.border[LEFT] + box.padding[LEFT],
               .y = box.y + box.border[TOP] + box.padding[TOP],
               .width = fmax(0, box.width - edges(&box, 1)),
               .height = isfinite(auto_height) ? auto_height - around : NAN,
               .wraps = !element_in(node, "marquee") || marquee_vertical(node),
               .rtl = rtl,
               .first = page.box_count,
               .align =
                   token_in("center -webkit-center -internal-center", align) ? 1
                   : (!strcmp(align, "right") || !strcmp(align, rtl ? "start" : "end"))
                       ? 2
                       : 0};
  int root = shrinks || !token_in("block list-item", display) ||
             element_in(node, "html") || !style_is(r, node, "overflow-x", "visible");
  flow.open = !root && !box.border[TOP] && !box.padding[TOP];
  box.last = 0;
  page.boxes[slot] = box;
  box.after = box.margin[BOTTOM];
  flow.node = node;
  flow.baseline = NAN;
  struct Floats outer = page.floats;
  if (root) {
    page.floats = (struct Floats){.left_until = -INFINITY,
                                  .right_until = -INFINITY,
                                  .top = -INFINITY,
                                  .end = -INFINITY};
  }
  if (token_in("flex inline-flex", display)) {
    flow.top = flex_children(r, node, flow.x, flow.y, flow.width, flow.height, depth);
  } else if (token_in("grid inline-grid", display)) {
    flow.top = grid_children(r, node, flow.x, flow.y, flow.width, flow.height, depth);
  } else if (token_in("table inline-table", display)) {
    flow.top = table_children(r, node, flow.x, flow.y, flow.width, depth);
  } else if (!replaced(node) || element_in(node, "button")) {
    flow_children(r, node, &flow, depth);
    end_line(&flow);
    if (root || box.border[BOTTOM] || box.padding[BOTTOM] || isfinite(auto_height)) {
      flow.top += flow.begun || !flow.open ? fmax(0, flow.margin) : 0;
    } else {
      box.after = collapse(box.after, flow.margin);
    }
  }
  if (root) {
    flow.top = fmax(flow.top, page.floats.end - flow.y);
    page.floats = outer;
  }
  if (!flow.begun && !flow.top && !strcmp(display, "list-item") &&
      !style_is(r, node, "list-style-type", "none")) {
    flow.top = text_line(r, node); /* the mark of an empty item */
  }
  if (!isfinite(auto_height)) {
    auto_height = ratio_height(r, node, &box);
  }
  box.baseline = flow.baseline + flow.y - box.y;
  box.height = isfinite(auto_height) ? fmax(auto_height, around) : flow.top + around;
  if (!isfinite(forced[1])) {
    box.height = limit_size(r, node, &box, 0, height, box.height);
  }
  box.last = page.box_count;
  box.right = box.x + box.border[LEFT] + flow.width;
  box.bottom = flow.y + flow.top + box.padding[BOTTOM];
  for (size_t i = slot + 1; i < box.last; i++) {
    const LayoutBox *inner = &page.boxes[i];
    int flows = !inner->positioned && inner->node && parent(inner->node) == node;
    box.right =
        fmax(box.right, inner->x + inner->width + (flows ? box.padding[RIGHT] : 0));
    box.bottom = fmax(box.bottom, inner->y + inner->height);
  }
  page.boxes[slot] = box;
  if (element_in(node, "marquee") && box.last > slot + 1) {
    int down = marquee_vertical(node);
    double start = INFINITY, end = -INFINITY;
    for (size_t i = slot + 1; i < box.last; i++) {
      const LayoutBox *inner = &page.boxes[i];
      start = fmin(start, down ? inner->y : inner->x);
      end = fmax(end, down ? inner->y + inner->height : inner->x + inner->width);
    }
    double room = down ? box.height - around : flow.width;
    double move =
        marquee_place(node, room, end - start) + (down ? flow.y : flow.x) - start;
    shift_boxes(slot + 1, box.last, down ? 0 : move, down ? move : 0);
  }
  if (node->scroll_x || (node->scroll_y && node->html.type == HTML_ELEMENT)) {
    shift_boxes(slot + 1, box.last, -node->scroll_x, -node->scroll_y);
  }
  if (style_is(r, node, "position", "relative")) {
    double left = style_length(r, node, "left", available),
           top = style_length(r, node, "top", height);
    left = isfinite(left) ? left : -style_length(r, node, "right", available);
    top = isfinite(top) ? top : -style_length(r, node, "bottom", height);
    shift_boxes(slot, box.last, isfinite(left) ? left : 0, isfinite(top) ? top : 0);
  }
  return slot;
}

/* Lays out an element with an absolute or fixed position. */
static void lay_out_later(ZxRuntime *r, Node *document, struct Later later) {
  Node *node = later.node;
  int fixed = style_is(r, node, "position", "fixed");
  double x = 0, y = fixed ? document->scroll_y : 0,
         width = viewport_size(r, document, 1), height = viewport_size(r, document, 0);
  for (Node *p = shown_parent(node); !fixed && p && p->html.type == HTML_ELEMENT;
       p = shown_parent(p)) {
    const LayoutBox *around = box_of(p);
    if (around && around->positioned) {
      x = around->x + around->border[LEFT];
      y = around->y + around->border[TOP];
      width = around->width - around->border[LEFT] - around->border[RIGHT];
      height = around->height - around->border[TOP] - around->border[BOTTOM];
      break;
    }
  }
  LayoutBox box;
  read_edges(r, node, &box, width);
  double left = style_length(r, node, "left", width),
         right = style_length(r, node, "right", width),
         top = style_length(r, node, "top", height),
         bottom = style_length(r, node, "bottom", height);
  double wide = given_size(r, node, &box, 1, width),
         high = given_size(r, node, &box, 0, height);
  char value[CSS_VALUE];
  style_value(r, node, "width", value);
  int fits = !strcmp(value, "fit-content");
  if (!isfinite(wide)) {
    double most = width - or_zero(left) - or_zero(right) - margins(&box, 1);
    wide = !fits && isfinite(left) && isfinite(right)
               ? most
               : fmin(natural_width(r, node, width, 0, 0), fmax(0, most));
  }
  wide = limit_size(r, node, &box, 1, width, wide);
  style_value(r, node, "height", value);
  if (!isfinite(high) && isfinite(top) && isfinite(bottom) &&
      strcmp(value, "fit-content")) {
    high = fmax(0, height - top - bottom - margins(&box, 0));
  }
  page.forced[0] = wide;
  page.forced[1] = high;
  size_t slot = lay_out(r, node, 0, 0, width, height, 1, 1);
  LayoutBox *made = &page.boxes[slot];
  double rest = width - or_zero(left) - or_zero(right) - wide - margins(&box, 1);
  if (isfinite(left) && isfinite(right) && rest > 0 && isnan(box.margin[LEFT])) {
    box.margin[LEFT] = made->margin[LEFT] = isnan(box.margin[RIGHT]) ? rest / 2 : rest;
    made->margin[RIGHT] = isnan(box.margin[RIGHT]) ? rest / 2 : made->margin[RIGHT];
  }
  double free_height = height - or_zero(top) - or_zero(bottom) - made->height;
  if (isfinite(top) && isfinite(bottom) && free_height > 0 && isnan(box.margin[TOP])) {
    box.margin[TOP] = made->margin[TOP] = free_height / 2;
  }
  double to_x = isfinite(left) ? x + left + or_zero(box.margin[LEFT])
                : isfinite(right)
                    ? x + width - right - or_zero(box.margin[RIGHT]) - wide
                    : later.x + or_zero(box.margin[LEFT]);
  double to_y = isfinite(top) ? y + top + or_zero(box.margin[TOP])
                : isfinite(bottom)
                    ? y + height - bottom - or_zero(box.margin[BOTTOM]) - made->height
                    : later.y + or_zero(box.margin[TOP]);
  shift_boxes(slot, made->last, to_x - made->x, to_y - made->y);
}

/* Lays out the document of NODE unless that has happened since page_open(). Returns the
 * box of NODE, or NULL if it has none. */
static LayoutBox *layout(ZxRuntime *r, Node *node) {
  Node *document = shown_root(node);
  if (document->html.type != HTML_DOCUMENT) {
    return NULL;
  }
  if (page.laid_out != document) {
    page.laid_out = document;
    page.box_count = page.later_count = 0;
    page.forced[0] = page.forced[1] = NAN;
    char display[CSS_VALUE];
    for (Node *n = first(document); n; n = next(n)) {
      if (n->html.type != HTML_ELEMENT) {
        continue;
      }
      display_of(r, n, display);
      if (strcmp(display, "none")) {
        lay_out(r, n, 0, 0, viewport_size(r, document, 1),
                viewport_size(r, document, 0), 0, 0);
      }
    }
    for (size_t i = 0; i < page.later_count; i++) {
      lay_out_later(r, document, page.later[i]);
    }
  }
  return box_of(node);
}
