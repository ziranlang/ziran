#include "ui.h"
#include "../../ui/css/grid.h"
#include "../../ui/css/motion.h"
#include "../../ui/layout/internal.h"
#include "../../ui/tree.h"
#include "../../zx/ui/internal.h"
#include <emscripten.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FIELD = 0x1f, ITEM = 0x1d, PAIR = 0x1c };

static struct {
  char *data;
  size_t used, size;
} out;

static void put(const char *text, size_t length) {
  if (out.used + length + 1 >= out.size) {
    size_t size = out.size ? out.size : 4096;
    while (size <= out.used + length + 1) {
      size *= 2;
    }
    char *data = realloc(out.data, size);
    if (!data) {
      zx_error("out of memory for a web UI inspection");
    }
    out.data = data;
    out.size = size;
  }
  for (size_t i = 0; i < length; i++) {
    unsigned char c = (unsigned char)text[i];
    out.data[out.used++] = c >= PAIR && c <= FIELD ? ' ' : (char)c;
  }
}

static void mark(char separator) {
  put("", 0);
  out.data[out.used++] = separator;
}

static void string(const char *text) {
  if (text) {
    put(text, strlen(text));
  }
}

static void property(const char *name, const char *format, ...) {
  char value[512];
  va_list list;
  va_start(list, format);
  vsnprintf(value, sizeof value, format, list);
  va_end(list);
  string(name);
  mark(PAIR);
  string(value);
  mark(ITEM);
}

static void length(const char *name, double pixels) {
  property(name, "%gpx", pixels);
}

static void alpha(char *text, size_t size, unsigned value) {
  double fraction = value / 255.0, rounded = round(fraction * 100) / 100;
  if (fabs(rounded * 255 - value) < 0.5) {
    snprintf(text, size, "%g", rounded);
  } else {
    snprintf(text, size, "%.3g", fraction);
  }
}

static void color(char *text, size_t size, unsigned long value) {
  unsigned a = style_background_alpha(value);
  unsigned long rgb = value & 0xffffffUL;
  unsigned r = (unsigned)(rgb >> 16) & 255, g = (unsigned)(rgb >> 8) & 255,
           b = (unsigned)rgb & 255;
  if (value == STYLE_TRANSPARENT) {
    a = r = g = b = 0;
  }
  if (a == 255) {
    snprintf(text, size, "rgb(%u, %u, %u)", r, g, b);
  } else {
    char fraction[16];
    alpha(fraction, sizeof fraction, a);
    snprintf(text, size, "rgba(%u, %u, %u, %s)", r, g, b, fraction);
  }
}

static const char *display(const Bundle *b, const Node *n, const Style *st) {
  if (st->flags & STYLE_DISPLAY) {
    switch (st->display) {
    case STYLE_DISPLAY_BLOCK:
      return st->inline_box ? "inline-block" : "block";
    case STYLE_DISPLAY_FLEX:
      return st->inline_box ? "inline-flex" : "flex";
    case STYLE_DISPLAY_GRID:
      return st->inline_box ? "inline-grid" : "grid";
    case STYLE_DISPLAY_NONE:
      return "none";
    case STYLE_DISPLAY_INLINE:
      return "inline";
    case STYLE_DISPLAY_LIST_ITEM:
      return "list-item";
    case STYLE_DISPLAY_TABLE:
      return st->inline_box ? "inline-table" : "table";
    case STYLE_DISPLAY_TABLE_ROW_GROUP:
      return "table-row-group";
    case STYLE_DISPLAY_TABLE_HEADER_GROUP:
      return "table-header-group";
    case STYLE_DISPLAY_TABLE_FOOTER_GROUP:
      return "table-footer-group";
    case STYLE_DISPLAY_TABLE_ROW:
      return "table-row";
    case STYLE_DISPLAY_TABLE_CELL:
      return "table-cell";
    }
  }
  if (n->tag == UI_TAG_li) {
    return "list-item";
  }
  switch (layout_node_kind(b, n)) {
  case ELEM_NONE:
    return "none";
  case ELEM_BLOCK:
  case ELEM_HR:
    return "block";
  case ELEM_BUTTON:
  case ELEM_INPUT:
    return "inline-block";
  case ELEM_ROW:
    return "table-row";
  case ELEM_CELL:
    return "table-cell";
  default:
    return "inline";
  }
}

static const char *alignment(int set, int value) {
  if (!set) {
    return "normal";
  }
  static const char *const names[] = {"flex-start", "center", "flex-end",
                                      "stretch",    "normal", "baseline"};
  return value >= 0 && value < 6 ? names[value] : "normal";
}

static const char *justification(int set, int value) {
  if (!set) {
    return "normal";
  }
  static const char *const names[] = {"flex-start",    "center",       "flex-end",
                                      "space-between", "space-around", "space-evenly"};
  return value >= 0 && value < 6 ? names[value] : "normal";
}

static const char *overflow(int value) {
  static const char *const names[] = {"visible", "clip", "visible",
                                      "hidden",  "auto", "scroll"};
  return value >= 0 && value < 6 ? names[value] : "visible";
}

static void extent(const char *name, int mode, int value, const char *initial) {
  if (mode == STYLE_PX) {
    length(name, value);
  } else if (mode == STYLE_PERCENT) {
    property(name, "%d%%", value);
  } else {
    property(name, "%s", initial);
  }
}

static void sides(const char *prefix, const short *values, int set, int fallback,
                  unsigned automatic) {
  static const char *const names[] = {"top", "right", "bottom", "left"};
  for (int i = 0; i < 4; i++) {
    char name[32];
    snprintf(name, sizeof name, "%s-%s", prefix, names[i]);
    if (automatic & (1u << i)) {
      property(name, "auto");
    } else {
      length(name, set ? values[i] : fallback);
    }
  }
}

static void borders(const Style *st) {
  static const char *const names[] = {"top", "right", "bottom", "left"};
  static const char *const styles[] = {"none",  "hidden", "dotted", "dashed",
                                       "solid", "double", "groove", "ridge",
                                       "inset", "outset"};
  for (int i = 0; i < 4; i++) {
    int style = (st->border_css.style_set & (1u << i))     ? st->border_css.style[i]
                : (st->flags & STYLE_BORDER) && st->border ? CSS_BORDER_SOLID
                                                           : CSS_BORDER_NONE;
    int width = (st->edge_width_set & (1u << i)) ? st->edge_width[i]
                : (st->flags & STYLE_BORDER)     ? st->border
                                                 : 0;
    if (style == CSS_BORDER_NONE || style == CSS_BORDER_HIDDEN) {
      width = 0;
    }
    char name[40];
    snprintf(name, sizeof name, "border-%s-style", names[i]);
    property(name, "%s", style >= 0 && style < 10 ? styles[style] : "none");
    snprintf(name, sizeof name, "border-%s-width", names[i]);
    length(name, width);
    char text[64];
    unsigned long edge = (st->edge_color_set & (1u << i))   ? st->edge_color[i]
                         : (st->flags & STYLE_BORDER_COLOR) ? st->border_color
                                                            : st->color;
    color(text, sizeof text, edge);
    snprintf(name, sizeof name, "border-%s-color", names[i]);
    property(name, "%s", text);
  }
  static const char *const corners[] = {"top-left", "top-right", "bottom-right",
                                        "bottom-left"};
  for (int i = 0; i < 4; i++) {
    char name[48];
    snprintf(name, sizeof name, "border-%s-radius", corners[i]);
    if (st->border_css.radius_set) {
      double horizontal = st->border_css.radius[i * 2],
             vertical = st->border_css.radius[i * 2 + 1];
      const char *unit = st->border_css.percent ? "%" : "px";
      if (horizontal == vertical) {
        property(name, "%g%s", horizontal, unit);
      } else {
        property(name, "%g%s %g%s", horizontal, unit, vertical, unit);
      }
    } else {
      length(name, (st->flags & STYLE_RADIUS) ? st->radius : 0);
    }
  }
}

static void shadows(const Style *st) {
  if (!st->shadows.count) {
    property("box-shadow", "none");
    return;
  }
  char text[512] = "";
  size_t used = 0;
  for (int i = 0; i < st->shadows.count && used < sizeof text; i++) {
    const BoxShadow *s = &st->shadows.layers[i];
    unsigned a = s->color >> 24;
    char fraction[16];
    alpha(fraction, sizeof fraction, a);
    used += (size_t)snprintf(
        text + used, sizeof text - used, "%srgba(%u, %u, %u, %s) %dpx %dpx %dpx %dpx%s",
        i ? ", " : "", (s->color >> 16) & 255, (s->color >> 8) & 255, s->color & 255,
        a == 255 ? "1" : fraction, s->x, s->y, s->blur, s->spread,
        s->inset ? " inset" : "");
  }
  property("box-shadow", "%s", text);
}

static void style_fields(const Bundle *b, int tag, const Node *n, const Style *st) {
  int dm, dp;
  float ds;
  layout_elem_defaults(tag, &dm, &dp, &ds);
  property("display", "%s", n ? display(b, n, st) : "block");
  static const char *const cursors[] = {"auto",       "pointer",     "text",
                                        "col-resize", "not-allowed", "none"};
  static const char *const spaces[] = {"normal", "nowrap", "pre", "pre-wrap",
                                       "pre-line"};
  property("cursor", "%s", st->cursor <= CURSOR_NONE ? cursors[st->cursor] : "auto");
  property("white-space", "%s",
           st->white_space <= WHITE_SPACE_PRE_LINE ? spaces[st->white_space]
                                                   : "normal");
  unsigned action = st->touch_action;
  if (action == TOUCH_AUTO || action == TOUCH_NONE || action == TOUCH_MANIPULATION) {
    property("touch-action", "%s",
             action == TOUCH_AUTO   ? "auto"
             : action == TOUCH_NONE ? "none"
                                    : "manipulation");
  } else {
    static const char *const horizontal[] = {"", "pan-left", "pan-right", "pan-x"};
    static const char *const vertical[] = {"", "pan-up", "pan-down", "pan-y"};
    const char *x = horizontal[action & 3], *y = vertical[(action >> 2) & 3];
    property("touch-action", "%s%s%s%s%s", x, *x && *y ? " " : "", y,
             (*x || *y) && (action & TOUCH_ZOOM) ? " " : "",
             action & TOUCH_ZOOM ? "pinch-zoom" : "");
  }
  property("box-sizing", "%s",
           st->box_sizing == BOX_SIZING_BORDER ? "border-box" : "content-box");
  static const char *const positions[] = {"static", "relative", "absolute", "fixed",
                                          "sticky"};
  property("position", "%s", st->position < 5 ? positions[st->position] : "static");
  static const char *const insets[] = {"top", "right", "bottom", "left"};
  for (int i = 0; i < 4; i++) {
    extent(insets[i], st->inset_mode[i], st->inset[i], "auto");
  }
  static const char *const directions[] = {"row", "column", "row-reverse",
                                           "column-reverse"};
  property("flex-direction", "%s",
           st->direction < 4 ? directions[st->direction] : "row");
  static const char *const wraps[] = {"nowrap", "wrap", "wrap-reverse"};
  property("flex-wrap", "%s", st->wrap < 3 ? wraps[st->wrap] : "nowrap");
  property("align-items", "%s", alignment(st->flags & STYLE_ALIGN, st->align));
  property("justify-content", "%s",
           justification(st->flags & STYLE_JUSTIFY, st->justify));
  static const char *const selves[] = {"auto",    "center",     "flex-end",
                                       "stretch", "flex-start", "baseline"};
  property("align-self", "%s", st->align_self < 6 ? selves[st->align_self] : "auto");
  sides("padding", st->padding, st->flags & STYLE_PADDING, dp, 0);
  sides("margin", st->margin, st->flags & STYLE_MARGIN, dm, st->margin_auto);
  length("width", n ? n->w : b->scene.w);
  length("height", n ? n->h : b->scene.h);
  extent("min-width", (st->flags & STYLE_MIN_WIDTH) ? st->min_width_mode : STYLE_AUTO,
         st->min_width, "auto");
  extent("min-height", (st->flags & STYLE_MIN_HEIGHT) ? STYLE_PX : STYLE_AUTO,
         st->min_height, "auto");
  extent("max-width", (st->flags & STYLE_MAX_WIDTH) ? st->max_width_mode : STYLE_AUTO,
         st->max_width, "none");
  extent("max-height", (st->flags & STYLE_MAX_HEIGHT) ? STYLE_PX : STYLE_AUTO,
         st->max_height, "none");
  length("font-size", (st->flags & STYLE_SIZE) || st->size ? st->size : ds ? ds : 16);
  property("font-weight", "%d", st->weight ? st->weight * 10 : 400);
  char text[64];
  color(text, sizeof text, (st->flags & STYLE_COLOR) ? st->color : 0);
  property("color", "%s", text);
  color(text, sizeof text, (st->flags & STYLE_BG) ? st->bg : STYLE_TRANSPARENT);
  property("background-color", "%s", text);
  if (st->background_image) {
    property("background-image", "url(\"%s\")", st->background_image);
  } else {
    property("background-image", "%s", st->background_gradient ? "gradient" : "none");
  }
  property("border-collapse", "%s", st->border_collapse ? "collapse" : "separate");
  borders(st);
  shadows(st);
  property("opacity", "%g", st->opacity_set ? st->opacity : 1.0);
  property("visibility", "%s",
           st->visibility == VISIBILITY_HIDDEN ? "hidden" : "visible");
  property("pointer-events", "%s", st->pointer_events == 1 ? "none" : "auto");
  property("overflow-x", "%s", overflow(st->overflow_x));
  property("overflow-y", "%s", overflow(st->overflow_y));
  static const char *const fits[] = {"fill", "contain", "cover"};
  property("object-fit", "%s", st->object_fit < 3 ? fits[st->object_fit] : "fill");
  static const char *const aligns[] = {"start", "center", "right", "left", "end"};
  property("text-align", "%s", aligns[st->text_align]);
  property("text-decoration-line", "%s",
           (st->decoration & DECORATION_UNDERLINE) &&
                   (st->decoration & DECORATION_LINE_THROUGH)
               ? "underline line-through"
           : st->decoration & DECORATION_UNDERLINE    ? "underline"
           : st->decoration & DECORATION_LINE_THROUGH ? "line-through"
                                                      : "none");
  if (st->flags & STYLE_LETTER_SPACING) {
    length("letter-spacing", st->letter_spacing);
  } else {
    property("letter-spacing", "normal");
  }
  length("word-spacing", st->word_spacing);
  if (st->fill_set & 3) {
    if ((st->fill_set & 3) == 2) {
      color(text, sizeof text, (st->flags & STYLE_COLOR) ? st->color : 0);
      property("fill", "%s", text);
    } else if (st->fill == STYLE_TRANSPARENT) {
      property("fill", "none");
    } else {
      color(text, sizeof text, st->fill);
      property("fill", "%s", text);
    }
  } else {
    property("fill", "rgb(0, 0, 0)");
  }
  const struct CssGridTracks *grid_lists[2] = {st->grid_columns, st->grid_rows};
  static const char *const grid_names[2] = {"grid-template-columns",
                                            "grid-template-rows"};
  int grid_gaps[2] = {(st->flags & STYLE_GAP) ? st->column_gap : 0,
                      (st->flags & STYLE_GAP) ? st->row_gap : 0};
  int grid_extents[2] = {n ? n->w : b->scene.w, n ? n->h : b->scene.h};
  for (int axis = 0; axis < 2; axis++) {
    const struct CssGridTracks *tracks = grid_lists[axis];
    if (!tracks || !tracks->count) {
      property(grid_names[axis], "none");
      continue;
    }
    double sizes[CSS_GRID_TRACKS] = {0};
    double mins[CSS_GRID_TRACKS] = {0};
    css_grid_resolve(tracks, grid_extents[axis], grid_gaps[axis], mins, mins, sizes,
                     tracks->count);
    char list[512] = "";
    size_t used = 0;
    for (unsigned i = 0; i < tracks->count && used < sizeof list; i++) {
      used += (size_t)snprintf(list + used, sizeof list - used, "%s%gpx", i ? " " : "",
                               sizes[i]);
    }
    property(grid_names[axis], "%s", list);
  }
  const short grid_lines[4] = {st->grid_column[0], st->grid_column[1], st->grid_row[0],
                               st->grid_row[1]};
  static const char *const line_names[4] = {"grid-column-start", "grid-column-end",
                                            "grid-row-start", "grid-row-end"};
  for (int i = 0; i < 4; i++) {
    if (!grid_lines[i]) {
      property(line_names[i], "auto");
    } else if (grid_lines[i] > CSS_GRID_SPAN) {
      property(line_names[i], "span %d", grid_lines[i] - CSS_GRID_SPAN);
    } else {
      property(line_names[i], "%d", grid_lines[i]);
    }
  }
  size_t animations = st->motion ? css_motion_animations(st->motion) : 0;
  char names[256] = "";
  for (size_t i = 0, used = 0; i < animations && used < sizeof names; i++) {
    CssAnimation animation = css_motion_animation(st->motion, i);
    used += (size_t)snprintf(names + used, sizeof names - used, "%s%s", i ? ", " : "",
                             animation.name ? animation.name : "none");
  }
  property("animation-name", "%s", animations ? names : "none");
  if (st->flags & STYLE_GAP) {
    length("row-gap", st->row_gap);
    length("column-gap", st->column_gap);
  } else {
    property("row-gap", "normal");
    property("column-gap", "normal");
  }
}

static void attributes(int index) {
  const CssNode *css = zx_ui_css_node(index);
  for (size_t i = 0; i < css->attribute_count; i++) {
    string(css->attributes[i].name);
    mark(PAIR);
    string(css->attributes[i].value);
    mark(ITEM);
  }
}

static int target;

static ZxValue inspect(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  const Bundle *b = zx_ui.bundle;
  out.used = 0;
  if (b && (target == -1 || target == -2)) {
    int body = target == -2;
    const Style *st = zx_ui_document_style(body);
    string(body ? "body" : "html");
    mark(FIELD);
    char text[96];
    snprintf(text, sizeof text, "0 0 %d %d", b->scene.w, b->scene.h);
    string(text);
    mark(FIELD);
    mark(FIELD);
    mark(FIELD);
    mark(FIELD);
    style_fields(b, body ? UI_TAG_body : UI_TAG_html, NULL, st);
  } else if (b && target >= 0 && target < b->nnode) {
    const Node *n = &b->node[target];
    string(ui_elements[n->tag].name);
    mark(FIELD);
    AppClip box = ui_node_window_box(b, target);
    char text[96];
    snprintf(text, sizeof text, "%d %d %d %d", box.x, box.y, box.w, box.h);
    string(text);
    mark(FIELD);
    string(n->text);
    mark(FIELD);
    attributes(target);
    mark(FIELD);
    for (int i = 0; i < n->nkids; i++) {
      snprintf(text, sizeof text, "%s%d", i ? " " : "", n->kids[i]);
      string(text);
    }
    mark(FIELD);
    style_fields(b, n->tag, n, &b->style[n->style_id]);
  }
  mark(0);
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE const char *zx_web_ui_inspect(int source) {
  target = source;
  return web_ui_call(inspect, NULL, 0, NULL) ? out.data : NULL;
}
