#include "internal.h"
#include "../choice.h"
#include "../gauge.h"
#include "../range.h"
#include "../rich_text.h"
#include "../select.h"
#include "../tree.h"
#include <limits.h>
#include <math.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "../css/border.h"
#include "../bidi.h"
#include "../css/css.h"

static const char *placeholder_text(const Node *n) {
  const char *text = "";
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == SEM_PLACEHOLDER && n->sem[i].type == SEM_STRING) {
      text = n->sem[i].str;
    }
  }
  return text;
}

int layout_field_offset(const Style *style, int multiline, int spare) {
  int align = style->align_content ? style->align_content - 1
              : multiline          ? JUSTIFY_START
                                   : JUSTIFY_CENTER;
  return spare <= 0                ? 0
         : align == JUSTIFY_CENTER ? spare / 2
         : align == JUSTIFY_END    ? spare
                                   : 0;
}

/* How far the letters of a field's first line stand below the top of its content. It
 * is the same with a value, with a placeholder and with neither. */
static int field_baseline(const Style *style, int multiline, TextFont face,
                          int height) {
  const int letters =
      platform_text_height(face.font, face.size, face.weight, face.italic);
  const int spare = height - letters;
  const int top = multiline   ? (layout_field_line(style, face) - letters) / 2
                  : spare < 0 ? spare / 2
                              : layout_field_offset(style, 0, spare);
  return top +
         platform_font_metrics(face.font, face.size, face.weight, face.italic).baseline;
}

int layout_field_width(Bundle *b, const Node *n, TextFont font) {
  const Style *style = &b->style[n->style_id];
  if (n->text_cols && !style->field_sizing) {
    /* Measure several columns together to retain fractional advances. */
    int zeros = text_font_width(font, "0000000000");
    int gutter =
        style->overflow_y == OVERFLOW_HIDDEN || style->overflow_y == OVERFLOW_CLIP
            ? 0
            : CONTROL_GUTTER;
    int64_t width = ((int64_t)zeros * n->text_cols + 5) / 10 + 1 + gutter;
    return width > INT_MAX / 4 ? INT_MAX / 4 : (int)width;
  }
  const char *text = select_string(n, SEM_VALUE);
  if (!*text) {
    text = placeholder_text(n);
  }
  int widest = 0;
  if (*text) {
    RichTextRuns rich = rich_text_runs(b, n, text, font, 0);
    TextLayout lines;
    text_layout_init_runs(&lines, text, INT_MAX / 4, select_tag(n, "textarea"), font,
                          rich.items, rich.count);
    for (size_t i = 0; i < lines.count; i++) {
      int width = text_layout_width(&lines, lines.lines[i].start, lines.lines[i].end);
      widest = width > widest ? width : widest;
    }
    text_layout_dispose(&lines);
    free(rich.items);
  }
  return widest + 1;
}

static void field_text(Bundle *b, const Node *n, const Style *metrics,
                       const char *value, int x, int y, int width, int height,
                       TextFont face, unsigned long color) {
  if (!*value) {
    return;
  }
  color = style_text_fill(metrics, color);
  RichTextRuns rich = rich_text_runs(b, n, value, face, color);
  const Style *field = &b->style[n->style_id];
  const int multiline = select_tag(n, "textarea");
  TextLayout text;
  text_layout_init_runs(&text, value, width, multiline, face, rich.items, rich.count);
  if (multiline && field->balanced) {
    text_layout_balance(&text, width, TEXT_WRAP);
  }
  text_layout_direct(&text, css_text_base(field), NULL, 0);
  const int letters =
      platform_text_height(face.font, face.size, face.weight, face.italic);
  const int line_height =
      multiline || rich.count
          ? layout_field_line((metrics->flags & STYLE_LINE_HEIGHT) ? metrics : field,
                              face)
          : letters;
  const int spare = height - (int)text.count * line_height;
  const int top =
      y + (line_height - letters) / 2 +
      (!multiline && spare < 0 ? spare / 2
                               : layout_field_offset(field, multiline, spare));
  for (size_t i = 0; i < text.count && (int)i * line_height < height; i++) {
    const int rtl = text_layout_rtl(&text, i);
    const int left =
        app_editor_align_offset(text_align_side(field->text_align, rtl), rtl, width,
                                text_layout_row_width(&text, i));
    layout_paint_row(b, &text, i, x + left, top + (int)i * line_height, color);
  }
  text_layout_dispose(&text);
  free(rich.items);
}

void layout_field_contents(Bundle *b, int index, const char *value, int *width,
                           int *height) {
  const Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  const int multiline = select_tag(n, "textarea");
  const TextFont font = layout_node_font(b, n);
  const int around_x = css_border_width(style, 1) + css_border_width(style, 3),
            around_y = css_border_width(style, 0) + css_border_width(style, 2);
  int padding[4];
  for (int i = 0; i < 4; i++) {
    padding[i] =
        (style->flags & STYLE_PADDING) && style->padding[i] > 0 ? style->padding[i] : 0;
  }
  const int room = n->w - around_x - padding[1] - padding[3];
  RichTextRuns rich = rich_text_runs(b, n, value, font, 0);
  TextLayout text;
  text_layout_init_runs(&text, value, room, multiline, font, rich.items, rich.count);
  const int wide = text_layout_row_width(&text, 0);
  *width = padding[1] + padding[3] + (multiline || wide < room ? room : wide);
  *height = padding[0] + padding[2] + around_y +
            layout_line_height(style, font.size, font.font, font.weight, font.italic) +
            ((int)text.count - 1) * layout_field_line(style, font);
  text_layout_dispose(&text);
  free(rich.items);
}

AppAppearance layout_appearance(const Style *style, unsigned kind, unsigned state) {
  unsigned scheme = style->color_scheme == COLOR_SCHEME_DARK    ? APP_SCHEME_DARK
                    : style->color_scheme == COLOR_SCHEME_LIGHT ? APP_SCHEME_LIGHT
                                                                : 0;
  return (AppAppearance){kind, state | scheme};
}

static int layout_gauge(Bundle *b, Node *n, const LayoutBox *box, GaugeKind kind) {
  const Style *style = &b->style[n->style_id];
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int edges_x = layout_box_edges_x(style, dp, 0);
  int edges_y = layout_box_edges_y(style, dp, 0);
  n->x = box->x;
  n->y = box->y;
  n->w = layout_limit_width(style, (style->flags & STYLE_WIDTH) ? box->width : 140,
                            box->available, edges_x);
  n->h = layout_limit_height(style, box->height ? box->height : 14, edges_y);
  if (n->w <= 0 || n->h <= 0) {
    return n->y + box->margin_bottom;
  }

  const int native =
      style->native_appearance && app_theme_parts && kind == GAUGE_PROGRESS;
  int radius = style->flags & STYLE_RADIUS ? box->radius : n->h / 2;
  unsigned long track = style->flags & STYLE_BG ? style->bg : 0x596472;
  unsigned long fill = style->flags & STYLE_ACCENT ? style->accent : 0x40aa88;
  int rect = layout_add_rect(b, n->x, n->y, n->w, n->h, track, radius, box->border,
                             box->border_color);
  b->scene.rect[rect].shadows = css_outer_shadows(style);
  if (native) {
    b->scene.rect[rect].appearance =
        layout_appearance(style, AppNativeProgressTrack, n->control_state);
  }
  const int fills = b->scene.nrect;

  GaugeModel gauge = ui_gauge_model(n, kind);
  int inset = box->border, width = n->w - 2 * inset, height = n->h - 2 * inset;
  if (width > 0 && height > 0) {
    int x = n->x + inset, y = n->y + inset;
    int fill_radius = radius > inset ? radius - inset : 0;
    if (gauge.position < 0) {
      /* A pattern indicates work with no known completion fraction. */
      for (int i = 0; i < 3; i++) {
        int left = (int)((long long)width * (2 * i + 1) / 7);
        int right = (int)((long long)width * (2 * i + 2) / 7);
        if (right > left) {
          layout_add_rect(b, x + left, y, right - left, height, fill, fill_radius, 0,
                          0);
        }
      }
    } else {
      int span = (int)lround(gauge.position * width);
      if (gauge.region == GAUGE_SUBOPTIMAL) {
        fill = 0xe0a64c;
      } else if (gauge.region == GAUGE_POOR) {
        fill = 0xe17b74;
      }
      if (span > 0) {
        layout_add_rect(b, x, y, span, height, fill, fill_radius, 0, 0);
      }
    }
  }
  for (int i = fills; native && i < b->scene.nrect; i++) {
    b->scene.rect[i].appearance =
        layout_appearance(style, AppNativeProgressFill, n->control_state);
  }
  if (n->event != 0xffff || n->context_event != 0xffff) {
    layout_add_button(b, n->x, n->y, n->w, n->h, 0, NULL, n->event, n->arg, 1, 0, 0, 0,
                      0, 0, 0, 0);
  }
  layout_register_gestures(b, n);
  return n->y + n->h + box->margin_bottom;
}

unsigned long (*app_theme_text)(AppAppearance, unsigned long);
int app_theme_parts;

/* The appearance that the platform draws. In a browser, a control with a background or
 * a border of its own keeps them, even with `appearance: auto`. */
static int native_appearance(const Style *style) {
  if (style->native_appearance >= STYLE_NATIVE_DANGER && !app_theme_parts) {
    return STYLE_NATIVE_NONE;
  }
#ifdef __EMSCRIPTEN__
  if (style->native_appearance == STYLE_NATIVE_AUTO &&
      (style->flags & (STYLE_BG | STYLE_BORDER))) {
    return STYLE_NATIVE_NONE;
  }
#endif
  return style->native_appearance;
}

int layout_themed(const Style *style) {
  return native_appearance(style) && app_theme_text;
}

/* The platform paints the face of a native control, so its text color goes with it. */
static unsigned long control_text(AppAppearance appearance, unsigned long color) {
  return app_theme_text ? app_theme_text(appearance, color) : color;
}

static int is_dark(unsigned long color) {
  return 299 * ((color >> 16) & 255) + 587 * ((color >> 8) & 255) +
             114 * (color & 255) <
         128000;
}

unsigned long layout_page_text(const Style *style) {
  return style->color_scheme == COLOR_SCHEME_DARK ? 0xffffff : 0;
}

unsigned long layout_page_background(const Style *style) {
  return style->color_scheme == COLOR_SCHEME_DARK ? 0x202020 : 0xffffff;
}

unsigned long layout_field_background(const Style *style, unsigned long text) {
  if ((style->flags & STYLE_BG) &&
      (!layout_themed(style) || is_dark(style->bg) != is_dark(text))) {
    return style->bg;
  }
  return is_dark(text) ? 0xf0f0f0 : 0x222222;
}

unsigned long layout_list_background(unsigned long text) {
  return is_dark(text) ? 0xffffff : 0x3b3b3b;
}

/* A stroke of a check mark, WIDTH thick, from the corner (X, Y) of the mark toward
 * (TO_X, TO_Y). It also reaches half its width back past the corner, so that two
 * strokes meet in a square. A turned group carries a rectangle that starts at the
 * whole point (AT_X, AT_Y); moving the group moves both. */
static void mark_stroke(Bundle *b, int idx, int at_x, int at_y, float x, float y,
                        float to_x, float to_y, int width, unsigned long color) {
  const float dx = to_x - x, dy = to_y - y, length = sqrtf(dx * dx + dy * dy);
  if (length <= 0 || width <= 0) {
    return;
  }
  const float c = dx / length, s = dy / length, half = width / 2.f;
  const float from_x = x - half * c, from_y = y - half * s;
  layout_paint(b, PaintTransformBegin, idx + 1);
  AppPaint *group = &b->scene.paint[b->scene.npaint - 1];
  group->line = -1;
  /* (AT_X + u, AT_Y + v) lands on FROM + u along the stroke + (v - half) across it. */
  const float turn[6] = {c,
                         s,
                         -s,
                         c,
                         from_x - c * at_x + s * (at_y + half),
                         from_y - s * at_x - c * (at_y + half)};
  memcpy(group->transform, turn, sizeof turn);
  layout_add_rect(b, at_x, at_y, (int)lroundf(length + half), width, color, 0, 0, 0);
  b->scene.paint[b->scene.npaint - 1].line = -1;
  layout_paint(b, PaintTransformEnd, 1);
  b->scene.paint[b->scene.npaint - 1].line = -1;
}

/* The face of a checkbox or radio button as Chrome draws it on Windows, for a box with
 * no border or background of the page's own: a 13px box with a gray edge, filled with
 * the accent color, Chrome's blue unless accent-color names one, while checked. The
 * default 20px of width or height also holds Chrome's margins, 4px left, 3px right,
 * 3px above and below; flex and grid items arrive with their width set, so the size
 * tells the default. The face is square, in the middle. */
static void choice_face(Bundle *b, int idx, int choice, AppClip slot, int margin_x,
                        int margin_y) {
  enum { EDGE = 0x767676, CHROME_ACCENT = 0x0075ff, FADED = 77 };

  const Node *n = &b->node[idx];
  const Style *st = &b->style[n->style_id];
  int x = slot.x, y = slot.y, w = slot.w, h = slot.h;
  if (margin_x && w > 7) {
    x += 4;
    w -= 7;
  }
  if (margin_y && h > 6) {
    y += 3;
    h -= 6;
  }
  const int side = w < h ? w : h;
  if (side <= 0) {
    return;
  }
  x += (w - side) / 2;
  y += (h - side) / 2;
  const int checked = select_flag(n, SEM_CHECKED);
  const int mixed = choice == 1 && n->indeterminate;
  const int disabled = select_flag(n, SEM_DISABLED);
  const unsigned long accent = (st->flags & STYLE_ACCENT) ? st->accent : CHROME_ACCENT;
  const unsigned long fill = disabled ? style_background_color(accent, FADED) : accent;
  const unsigned long edge = disabled ? style_background_color(EDGE, FADED) : EDGE;
  const unsigned long mark = is_dark(accent) ? 0xffffff : 0x000000;
  if (choice == 2) {
    layout_add_rect(b, x, y, side, side, 0xffffff, side / 2, 1, checked ? fill : edge);
    if (checked) {
      const int inset = (side + 2) / 4, dot = side - 2 * inset;
      layout_add_rect(b, x + inset, y + inset, dot, dot, fill, dot / 2, 0, 0);
    }
    return;
  }
  if (!checked && !mixed) {
    layout_add_rect(b, x, y, side, side, 0xffffff, 2, 1, edge);
    return;
  }
  layout_add_rect(b, x, y, side, side, fill, 2, 0, 0);
  const int stroke = side * 16 >= 150 ? (side * 16 + 50) / 100 : 1;
  if (mixed) {
    const int inset = (side * 2 + 5) / 10;
    layout_add_rect(b, x + inset, y + (side - stroke) / 2, side - 2 * inset, stroke,
                    mark, 0, 0, 0);
    return;
  }
  /* Chrome's mark: from 20% across and 50% down to 40% and 70%, then up to 80% and
   * 30%. */
  const float corner_x = x + side * .4f, corner_y = y + side * .7f;
  mark_stroke(b, idx, x, y, corner_x, corner_y, x + side * .2f, y + side * .5f, stroke,
              mark);
  mark_stroke(b, idx, x, y, corner_x, corner_y, x + side * .8f, y + side * .3f, stroke,
              mark);
}

int layout_input(Bundle *b, int idx, const LayoutBox *box) {
  Node *n = &b->node[idx];
  GaugeKind gauge = ui_gauge_kind(n);
  if (gauge) {
    return layout_gauge(b, n, box, gauge);
  }
  if (select_tag(n, "input") && !strcasecmp(select_string(n, SEM_TYPE), "submit")) {
    return layout_button(b, idx, box);
  }
  Style *st = &b->style[n->style_id];
  int bx = box->x, by = box->y, bw = box->width, avail = box->available;
  int fixed_h = box->height, mb = box->margin_bottom;
  int radius = box->radius, border = box->border;
  unsigned long color = box->color, border_color = box->border_color;
  const float size = box->size;
  int font = box->font, weight = box->weight, italic = box->italic;
  int pt = box->padding[0], pr = box->padding[1];
  int pb = box->padding[2], pl = box->padding[3];
  int cx = box->content_x, cy = box->content_y;

  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int edges_x = layout_box_edges_x(st, dp, 0);
  int edges_y = layout_box_edges_y(st, dp, 0);

  if (range_kind(n)) {
    int iw =
        layout_limit_width(st, (st->flags & STYLE_WIDTH) ? bw : 140, avail, edges_x);
    int ih = layout_limit_height(st, fixed_h ? fixed_h : 32, edges_y);
    range_paint(b, n, bx, by, iw, ih, color);
    layout_register_gestures(b, n);
    return by + ih + mb;
  }
  int choice = choice_kind(n);
  if (choice) {
    int iw =
        layout_limit_width(st, (st->flags & STYLE_WIDTH) ? bw : 20, avail, edges_x);
    int ih = layout_limit_height(st, fixed_h ? fixed_h : 20, edges_y);
    int checked = select_flag(n, SEM_CHECKED), mixed = choice == 1 && n->indeterminate;
    unsigned long accent = (st->flags & STYLE_ACCENT) ? st->accent : color;
    int corner = choice == 2 ? (iw < ih ? iw : ih) / 2 : radius;
    /* A browser keeps these two faces even with a background of the page's own. */
    const int native = st->native_appearance == STYLE_NATIVE_SWITCH
                           ? native_appearance(st)
                           : st->native_appearance;
    /* A box with no border or background of the page's own has the face of Chrome. */
    const int styled = (st->flags & (STYLE_BG | STYLE_BORDER)) || st->edge_width_set ||
                       st->border_css.style_set;
    int rect =
        native || styled
            ? layout_add_rect(b, bx, by, iw, ih,
                              (st->flags & STYLE_BG) ? st->bg : STYLE_TRANSPARENT,
                              corner, border ? border : 2,
                              (checked || mixed) ? accent : border_color)
            : -1;
    if (rect < 0) {
      choice_face(b, idx, choice, (AppClip){bx, by, iw, ih}, iw == 20, ih == 20);
    } else if (native) {
      b->scene.rect[rect].appearance =
          layout_appearance(st,
                            native == STYLE_NATIVE_SWITCH ? AppNativeSwitch
                            : choice == 2                 ? AppNativeRadio
                                                          : AppNativeCheck,
                            n->control_state);
    } else if (checked && choice == 2) {
      int inset = (iw < ih ? iw : ih) / 4;
      layout_add_rect(b, bx + inset, by + inset, iw - 2 * inset, ih - 2 * inset, accent,
                      corner, 0, 0);
    } else if (checked || mixed) {
      layout_add_rect(b, bx, by, iw, ih, accent, corner, 0, 0);
      unsigned long mark = color;
      if (mark == accent) {
        mark = (((accent >> 16) & 255) + ((accent >> 8) & 255) + (accent & 255)) > 384
                   ? 0
                   : 0xffffff;
      }
      if (mixed) {
        int inset = iw / 4, height = ih / 8;
        if (height < 2) {
          height = ih < 2 ? ih : 2;
        }
        layout_add_rect(b, bx + inset, by + (ih - height) / 2, iw - 2 * inset, height,
                        mark, 0, 0, 0);
      } else {
        layout_add_text(b, bx + (iw - 16) / 2,
                        by + (ih - platform_text_height(font, 16, 70, 0)) / 2, 16, font,
                        70, 0, mark, "✓");
        b->scene.paint[b->scene.npaint - 1].line = -1;
      }
    }
    n->x = bx;
    n->y = by;
    n->w = iw;
    n->h = ih;
    layout_add_button(b, bx, by, iw, ih, 0, NULL, 0, idx, 6, size, font, weight, italic,
                      corner, 0, 0);
    layout_register_gestures(b, n);
    return by + ih + mb;
  }
  int wanted = 140;
  int intrinsic = (st->field_sizing || n->text_cols) && !n->select_prepared;
  if ((st->flags & STYLE_WIDTH) && !(intrinsic && st->width_mode == STYLE_AUTO)) {
    wanted = bw;
  } else if (intrinsic) {
    wanted = layout_field_width(
                 b, n, (TextFont){font, size, weight, italic, st->letter_spacing}) +
             pl + pr;
    if (st->field_sizing && avail > 0 && wanted > avail) {
      wanted = avail;
    }
  }
  int iw = layout_limit_width(st, wanted, avail, edges_x);
  int line = layout_line_height(st, size, font, weight, italic);
  int lines = n->text_rows ? n->text_rows : 1;
  if (st->field_sizing && !fixed_h && n->text_rows) {
    const char *value = select_string(n, SEM_VALUE);
    TextLayout text;
    TextFont face = {font, size, weight, italic, st->letter_spacing};
    RichTextRuns rich = rich_text_runs(b, n, value, face, color);
    text_layout_init_runs(&text, value, iw - pl - pr, 1, face, rich.items, rich.count);
    lines = text.count > 0 ? (int)text.count : 1;
    text_layout_dispose(&text);
    free(rich.items);
  }
  int text_h = line * lines;
  if (st->field_sizing && !((st->flags & STYLE_LINE_HEIGHT) && st->line_height >= 0)) {
    /* The lines stand as close as they are drawn. */
    text_h = line + (lines - 1) * layout_field_line(
                                      st, (TextFont){font, size, weight, italic, 0});
  }
  int ih = layout_limit_height(st, fixed_h ? fixed_h : text_h + pt + pb, edges_y);
  const SemAttr *val = NULL;
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == SEM_VALUE) {
      val = &n->sem[i];
    }
  }
  layout_add_rect(b, bx, by, iw, ih, layout_field_background(st, color), radius, border,
                  border_color);
  AppRect *field = &b->scene.rect[b->scene.nrect - 1];
  const int face_paint = b->scene.npaint - 1;
  field->shadows = css_outer_shadows(st);
  int native = native_appearance(st);
  if (native) {
    field->appearance = layout_appearance(
        st, n->select_prepared ? AppNativeSelect : AppNativeEntry, n->control_state);
    color = control_text(field->appearance, color);
  }
  int first_text = b->scene.ntext;
  float spacing = st->letter_spacing;
  int editor_draws_value = n->editing && val && val->type == SEM_STRING && *val->str;
#ifndef __ANDROID__
  editor_draws_value = editor_draws_value &&
                       (layout_themed(st) || ((st->flags & STYLE_BG) &&
                                              style_background_alpha(st->bg) < 255));
#endif
  if (n->select_prepared) {
    int text_y = by + (ih - platform_text_height(font, size, weight, italic)) / 2;
    const int mirrored = st->text_direction, arrow = 20;
    const int room = iw - pl - pr - arrow;
    layout_label(b, st, select_label(b, n),
                 (TextFont){font, size, weight, italic, spacing},
                 (AppClip){bx + pl + (mirrored ? arrow : 0), by + 1,
                           room < 1 ? 1 : room, ih - 2},
                 0, text_y, color);
    if (!native) {
      layout_add_text(b, mirrored ? bx + pl : bx + iw - pr - 12, text_y, size, font,
                      weight, italic, color, "▾");
    }
  } else if (val && val->type == SEM_STRING) {
    /* The active editor draws the text over the scene-drawn field. */
    if (!editor_draws_value) {
      field_text(b, n, st, val->str, cx, cy, iw - pl - pr, ih - pt - pb,
                 (TextFont){font, size, weight, italic, spacing}, color);
    }
  } else {
    field_text(b, n, st, n->text ? n->text : "", cx, cy, iw - pl - pr, ih - pt - pb,
               (TextFont){font, size, weight, italic, spacing}, color);
  }
  int hint_from = b->scene.ntext;
  const char *hint_text = placeholder_text(n);
  if (!n->select_prepared && !editor_draws_value && hint_from == first_text &&
      *hint_text) {
    const Style *hint = n->placeholder_style ? &b->style[n->placeholder_style - 1] : st;
    TextFont face = {(hint->flags & STYLE_FONT) ? hint->font : font,
                     (hint->flags & STYLE_SIZE) ? hint->size : size,
                     (hint->flags & STYLE_WEIGHT) ? hint->weight : weight,
                     (hint->flags & STYLE_ITALIC) ? hint->italic : italic,
                     (hint->flags & STYLE_LETTER_SPACING) ? hint->letter_spacing
                                                          : spacing};
    spacing = face.spacing;
    field_text(b, n, hint, hint_text, cx, cy, iw - pl - pr, ih - pt - pb, face,
               (hint->flags & STYLE_COLOR) ? hint->color : color);
  }
  for (int i = face_paint + 1; i < b->scene.npaint; i++) {
    b->scene.paint[i].line = -1;
  }
  /* The label of a list stands in the middle of the whole box. */
  const int above = n->select_prepared ? 0 : cy - by,
            room = n->select_prepared ? ih : ih - pt - pb;
  b->scene.paint[face_paint].line =
      (short)(above + field_baseline(st, select_tag(n, "textarea"),
                                     (TextFont){font, size, weight, italic, 0}, room));
  for (int i = first_text; i < b->scene.ntext; i++) {
    AppText *line = &b->scene.text[i];
    line->letter_spacing = spacing;
    if (n->select_prepared && i == first_text) {
      continue;
    }
    line->clip_x = bx + 1;
    line->clip_y = by + 1;
    line->clip_w = iw > 2 ? iw - 2 : 1;
    line->clip_h = ih > 2 ? ih - 2 : 1;
    for (int j = 0; j < n->nsem; j++) {
      if (n->sem[j].key == SEM_TYPE && n->sem[j].type == SEM_STRING &&
          !strcmp(n->sem[j].str, "password") && i < hint_from) {
        line->password = 1;
      }
    }
  }
  n->x = bx;
  n->y = by;
  n->w = iw;
  n->h = ih;
  layout_add_button(b, bx, by, iw, ih, 0, NULL, 0, idx, n->select_prepared ? 4 : 3,
                    size, font, weight, italic, radius, 0, 0);
  b->scene.button[b->scene.nbutton - 1].foreground = style_text_fill(st, color);
  layout_register_gestures(b, n);
  return by + ih + mb;
}

/* Whether the text of a node is more than white space and places of inline boxes. */
static int has_letters(const Node *n) {
  const char *text = n->text ? n->text : "";
  while (*(text += strspn(text, " \t\r\n\f"))) {
    if (strncmp(text, "\xef\xbf\xbc", 3)) {
      return 1;
    }
    text += 3;
  }
  return 0;
}

static int switched_on(const Node *n) {
  const SemAttr *a = ui_node_attribute(n, SEM_ARIA_CHECKED);
  return a && (a->type == SEM_STRING ? !strcmp(a->str, "true") : a->int_value != 0);
}

int layout_button(Bundle *b, int idx, const LayoutBox *box) {
  Node *n = &b->node[idx];
  Style *st = &b->style[n->style_id];
  int bx = box->x, by = box->y, bw = box->width, avail = box->available;
  int fixed_h = box->height, mb = box->margin_bottom;
  int radius = box->radius, border = box->border;
  unsigned long color = box->color, border_color = box->border_color;
  const float size = box->size;
  int font = box->font, weight = box->weight, italic = box->italic;
  int pt = box->padding[0], pr = box->padding[1];
  int pb = box->padding[2], pl = box->padding[3];
  int cy = box->content_y;

  unsigned long bb = (st->flags & STYLE_BG) ? st->bg
                     : is_dark(color)       ? 0xdddddd
                                            : 0x333333;
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int edges_x = layout_box_edges_x(st, dp, 0);
  int edges_y = layout_box_edges_y(st, dp, 0);
  const TextFont face_font = {font, size, weight, italic, st->letter_spacing};
  int visual_children = 0;
  for (int i = 0; i < n->nkids; i++) {
    if (layout_node_visible(b, n->kids[i]) &&
        layout_node_kind(b, &b->node[n->kids[i]]) != ELEM_INLINE) {
      visual_children = 1;
      break;
    }
  }
  /* Child boxes paint their own labels. Only a direct label needs a line
   * in the scene's pool, or shaping for wrapping at the final width. */
  char *label = NULL;
  int tw = 0, width = bw;
  TextBreakMode mode = TEXT_SINGLE_LINE;
  if (!visual_children) {
    if (b->nlines >= MAX_TEXT + MAX_BUTTON) {
      bundle_fatal("too many text allocations");
    }
    app_room(&b->scene, APP_ROOM_LINE, b->nlines + 1);
    label = layout_styled_text(n, st);
    b->linepool[b->nlines++] = label;
    mode = layout_break_mode(st, label);
    tw = strchr(label, '\n') ? layout_text_width(n, st, face_font)
                             : text_font_width(face_font, label);
    if (!(st->flags & STYLE_WIDTH)) {
      width = tw + pl + pr;
      if (width > avail) {
        int minimum = layout_text_minimum(n, st, face_font) + pl + pr;
        width = minimum > avail ? minimum : avail;
      }
    }
  } else if (!(st->flags & STYLE_WIDTH) || st->width_mode == STYLE_AUTO) {
    width =
        layout_content_width(b, n, avail, size, font, weight, italic, SIZE_IN_BUTTON) +
        pl + pr;
    if (width > avail) {
      int minimum = layout_content_width(b, n, avail, size, font, weight, italic,
                                         SIZE_IN_BUTTON | SIZE_MINIMUM) +
                    pl + pr;
      width = minimum > avail ? minimum : avail;
    }
  }
  int bwidth = layout_limit_width(st, width, avail, edges_x);
  int content_width = bwidth - pl - pr;
  if (content_width < 1) {
    content_width = 1;
  }
  const int base = css_text_base(st);
  int wrapped =
      !visual_children &&
      ((mode != TEXT_SINGLE_LINE && (tw > content_width || strchr(label, '\n'))) ||
       base != BIDI_LTR || !text_layout_plain(label, strlen(label)));
  TextLayout text = {0};
  if (wrapped) {
    text_layout_init_cached(&text, label, content_width, mode, face_font, NULL, 0);
    text_layout_direct(&text, base, NULL, 0);
  }
  int intrinsic = visual_children &&
                  (!(st->flags & STYLE_HEIGHT) ||
                   (st->height_mode != STYLE_PX && st->height_mode != STYLE_BORDER_PX));
  int line_height = wrapped || (!intrinsic && !fixed_h)
                        ? layout_line_height(st, size, font, weight, italic)
                        : 0;
  int text_height = line_height * (wrapped ? (int)text.count : 1);
  int bh =
      intrinsic
          ? 0
          : layout_limit_height(st, fixed_h ? fixed_h : text_height + pt + pb, edges_y);
  n->x = bx;
  n->y = by;
  n->w = bwidth;
  n->h = bh;
  int arg = n->arg < 0 ? 0 : n->arg;
  int face = b->scene.nbutton;
  AppAppearance appearance = {0};
  int native = native_appearance(st);
  if (native) {
    appearance =
        layout_appearance(st,
                          native == STYLE_NATIVE_PRIMARY  ? AppNativePrimaryButton
                          : native == STYLE_NATIVE_FLAT   ? AppNativeFlatButton
                          : native == STYLE_NATIVE_DANGER ? AppNativeDangerButton
                          : native == STYLE_NATIVE_SWITCH ? AppNativeSwitch
                                                          : AppNativeButton,
                          n->control_state);
    if (native == STYLE_NATIVE_SWITCH && switched_on(n)) {
      appearance.state |= CSS_CHECKED;
    }
    color = control_text(appearance, color);
  }
  layout_add_button(b, bx, by, bwidth, bh, bb, label, n->event, arg, 0, size, font,
                    weight, italic, radius, border, border_color);
  b->scene.button[b->scene.nbutton - 1].foreground = style_text_fill(st, color);
  b->scene.button[b->scene.nbutton - 1].letter_spacing = st->letter_spacing;
  b->scene.button[b->scene.nbutton - 1].shadows = css_outer_shadows(st);
  b->scene.button[b->scene.nbutton - 1].appearance = appearance;
  if (wrapped) {
    b->scene.button[b->scene.nbutton - 1].label = NULL;
    int y = by + pt + (bh - pt - pb - text_height) / 2 +
            layout_line(face_font, line_height).top;
    const int first = b->scene.ntext;
    for (size_t i = 0; i < text.count; i++) {
      const int side = (st->flags & STYLE_TEXT_ALIGN)
                           ? text_align_side(st->text_align, text_layout_rtl(&text, i))
                           : 1;
      const int spare = content_width - text_layout_row_width(&text, i);
      const int x = bx + pl + (side == 1 ? spare / 2 : side == 2 ? spare : 0);
      layout_paint_row(b, &text, i, x, y + (int)i * line_height,
                       style_text_fill(st, color));
    }
    for (int i = first; i < b->scene.ntext; i++) {
      AppText *paint = &b->scene.text[i];
      paint->clip_x = bx + pl;
      paint->clip_y = by + pt;
      paint->clip_w = content_width;
      paint->clip_h = bh - pt - pb;
      if (paint->clip_h < 1) {
        paint->clip_h = 1;
      }
    }
    text_layout_dispose(&text);
  }
  const int flex = (st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX;
  if (visual_children && !flex && has_letters(n)) {
    /* Its text and boxes form lines, in the middle unless the style says otherwise. */
    const unsigned flags = st->flags;
    const unsigned char align = st->text_align;
    if (!(flags & STYLE_TEXT_ALIGN)) {
      st->flags |= STYLE_TEXT_ALIGN;
      st->text_align = TEXT_ALIGN_CENTER;
    }
    LayoutBox lines = *box;
    lines.content_x = bx + pl;
    lines.content_y = by + pt;
    lines.first_line_advance = 0;
    lines.color = color;
    LayoutMark start = layout_scene_mark(b);
    int height = layout_flow(b, n, 0, content_width, &lines) - by - pt;
    st->flags = flags;
    st->text_align = align;
    if (intrinsic) {
      bh = layout_limit_height(st, height + pt + pb, edges_y);
    }
    int spare = (bh - pt - pb - height) / 2;
    layout_scene_shift(b, start, layout_scene_mark(b), 0, spare);
    for (int i = 0; i < n->nkids; i++) {
      layout_shift_nodes(b, n->kids[i], 0, spare);
    }
    b->scene.button[face].h = n->h = bh;
  } else if (visual_children) {
    Style child_layout = *st;
    if (intrinsic) {
      child_layout.padding[0] = pt;
      child_layout.padding[1] = pr;
      child_layout.padding[2] = pb;
      child_layout.padding[3] = pl;
    }
    if (flex && st->direction != FLEX_COLUMN && st->direction != FLEX_COLUMN_REVERSE) {
      layout_flex_row(b, n, &child_layout, bx, by, bwidth, bwidth - pl - pr, cy, color,
                      size, font, weight, italic, intrinsic ? -1 : bh);
    } else {
      layout_flex_column(b, n, &child_layout, bx, by, bwidth, bwidth - pl - pr, cy,
                         color, size, font, weight, italic, intrinsic ? -1 : bh);
    }
    bh = n->h;
    b->scene.button[face].h = bh;
  }
  layout_register_gestures(b, n);
  return by + bh + mb;
}
