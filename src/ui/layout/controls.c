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

int layout_field_text(Bundle *b, const Node *n, TextFont font) {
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
  RichTextRuns rich = rich_text_runs(b, n, value, face, color);
  const Style *field = &b->style[n->style_id];
  const int multiline = select_tag(n, "textarea");
  if (!multiline && !rich.count) {
    int align = (field->flags & STYLE_TEXT_ALIGN) ? field->text_align : 0;
    int left = x + app_editor_align_offset(align, width, text_font_width(face, value));
    int text_height =
        platform_text_height(face.font, face.size, face.weight, face.italic);
    int spare = height - text_height;
    layout_add_text(b, left,
                    y + (spare < 0 ? spare / 2 : layout_field_offset(field, 0, spare)),
                    face.size, face.font, face.weight, face.italic, color, value);
    return;
  }
  TextLayout text;
  text_layout_init_runs(&text, value, width, multiline, face, rich.items, rich.count);
  int line_height =
      (metrics->flags & STYLE_LINE_HEIGHT) && metrics->line_height >= 0
          ? (int)lroundf(metrics->line_height *
                         (metrics->line_height_relative ? face.size : 1))
          : platform_text_height(face.font, face.size, face.weight, face.italic);
  const int top =
      y + layout_field_offset(field, multiline, height - (int)text.count * line_height);
  for (size_t i = 0; i < text.count && (int)i * line_height < height; i++) {
    TextLine line = text.lines[i];
    int left = x;
    for (size_t at = line.start; at < line.end;) {
      size_t run = text_layout_run(&text, at);
      TextRun part =
          run < rich.count ? rich.items[run] : (TextRun){line.end, face, color, 0, 0};
      size_t end = part.end < line.end ? part.end : line.end;
      layout_append_line(b, left, top + (int)i * line_height, part.font.size,
                         part.font.font, part.font.weight, part.font.italic, part.color,
                         value + at, (int)(end - at));
      int span_width = text_layout_width(&text, at, end);
      int text_height = platform_text_height(part.font.font, part.font.size,
                                             part.font.weight, part.font.italic);
      if (part.decoration & 1) {
        layout_add_rect(b, left, top + (int)i * line_height + text_height - 1,
                        span_width, 1, part.color, 0, 0, 0);
      }
      if (part.decoration & 2) {
        layout_add_rect(b, left, top + (int)i * line_height + text_height / 2,
                        span_width, 1, part.color, 0, 0, 0);
      }
      left += span_width;
      at = end;
    }
  }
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
    int rect = layout_add_rect(
        b, bx, by, iw, ih, (st->flags & STYLE_BG) ? st->bg : STYLE_TRANSPARENT, corner,
        border ? border : 2, (checked || mixed) ? accent : border_color);
    /* A browser keeps these two faces even with a background of the page's own. */
    const int native = st->native_appearance == STYLE_NATIVE_SWITCH
                           ? native_appearance(st)
                           : st->native_appearance;
    if (native) {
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
  if ((st->flags & STYLE_WIDTH) &&
      !(st->field_sizing && st->width_mode == STYLE_AUTO)) {
    wanted = bw;
  } else if (st->field_sizing && !n->select_prepared) {
    wanted = layout_field_text(
                 b, n, (TextFont){font, size, weight, italic, st->letter_spacing}) +
             pl + pr;
    wanted = wanted > avail && avail > 0 ? avail : wanted;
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
    text_h = line + (lines - 1) * platform_text_height(font, size, weight, italic);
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
    layout_add_text(b, bx + pl, text_y, size, font, weight, italic, color,
                    select_label(b, n));
    if (b->scene.ntext > first_text) {
      AppText *line = &b->scene.text[b->scene.ntext - 1];
      line->clip_x = bx + pl;
      line->clip_y = by + 1;
      line->clip_w = iw - pl - pr - 20;
      line->clip_h = ih - 2;
      if (line->clip_w < 1) {
        line->clip_w = 1;
      }
    }
    if (!native) {
      layout_add_text(b, bx + iw - pr - 12, text_y, size, font, weight, italic, color,
                      "▾");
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
    field_text(b, n, (hint->flags & STYLE_LINE_HEIGHT) ? hint : st, hint_text, cx, cy,
               iw - pl - pr, ih - pt - pb, face,
               (hint->flags & STYLE_COLOR) ? hint->color : color);
  }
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
  b->scene.button[b->scene.nbutton - 1].foreground = color;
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

  char *label;
  int tw, bh, bwidth;
  unsigned long bb = (st->flags & STYLE_BG) ? st->bg
                     : is_dark(color)       ? 0xdddddd
                                            : 0x333333;

  if (b->scene.nbutton >= MAX_BUTTON) {
    bundle_fatal("too many buttons");
  }
  if (b->nlines >= MAX_TEXT + MAX_BUTTON) {
    bundle_fatal("too many text allocations");
  }
  label = layout_styled_text(n, st);
  b->linepool[b->nlines++] = label;
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int edges_x = layout_box_edges_x(st, dp, 0);
  int edges_y = layout_box_edges_y(st, dp, 0);
  const TextFont face_font = {font, size, weight, italic, st->letter_spacing};
  const TextBreakMode mode = layout_break_mode(st, label);
  tw = strchr(label, '\n') ? layout_text_width(n, st, face_font)
                           : text_font_width(face_font, label);
  int natural = tw + pl + pr;
  if (natural > avail) {
    int minimum = layout_text_minimum(n, st, face_font) + pl + pr;
    natural = minimum > avail ? minimum : avail;
  }
  bwidth =
      layout_limit_width(st, (st->flags & STYLE_WIDTH) ? bw : natural, avail, edges_x);
  int visual_children = 0;
  for (int i = 0; i < n->nkids; i++) {
    if (layout_node_visible(b, n->kids[i]) &&
        layout_node_kind(b, &b->node[n->kids[i]]) != ELEM_INLINE) {
      visual_children++;
    }
  }
  if (visual_children && (!(st->flags & STYLE_WIDTH) || st->width_mode == STYLE_AUTO)) {
    /* A nested label lives on its own node. Measuring the button's direct
     * text alone would leave only the horizontal padding for its contents. */
    int preferred =
        layout_content_width(b, n, avail, size, font, weight, italic, SIZE_IN_BUTTON) +
        pl + pr;
    if (preferred > avail) {
      int minimum = layout_content_width(b, n, avail, size, font, weight, italic,
                                         SIZE_IN_BUTTON | SIZE_MINIMUM) +
                    pl + pr;
      preferred = minimum > avail ? minimum : avail;
    }
    bwidth = layout_limit_width(st, preferred, avail, edges_x);
  }
  int content_width = bwidth - pl - pr;
  if (content_width < 1) {
    content_width = 1;
  }
  int wrapped = !visual_children && mode != TEXT_SINGLE_LINE &&
                (tw > content_width || strchr(label, '\n'));
  int line_height = layout_line_height(st, size, font, weight, italic);
  TextLayout text = {0};
  if (wrapped) {
    text_layout_init_cached(&text, label, content_width, mode, face_font, NULL, 0);
  }
  int text_height = line_height * (wrapped ? (int)text.count : 1);
  int intrinsic = visual_children &&
                  (!(st->flags & STYLE_HEIGHT) ||
                   (st->height_mode != STYLE_PX && st->height_mode != STYLE_BORDER_PX));
  bh = intrinsic ? 0
                 : layout_limit_height(st, fixed_h ? fixed_h : text_height + pt + pb,
                                       edges_y);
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
  b->scene.button[b->scene.nbutton - 1].foreground = color;
  b->scene.button[b->scene.nbutton - 1].letter_spacing = st->letter_spacing;
  b->scene.button[b->scene.nbutton - 1].shadows = css_outer_shadows(st);
  b->scene.button[b->scene.nbutton - 1].appearance = appearance;
  if (wrapped) {
    b->scene.button[b->scene.nbutton - 1].label = NULL;
    int align = (st->flags & STYLE_TEXT_ALIGN) ? st->text_align : 1;
    int y = by + pt + (bh - pt - pb - text_height) / 2 +
            (line_height - platform_text_height(font, size, weight, italic)) / 2;
    for (size_t i = 0; i < text.count; i++) {
      TextLine line = text.lines[i];
      int spare = content_width - text_layout_width(&text, line.start, line.end);
      int x = bx + pl + (align == 1 ? spare / 2 : align == 2 ? spare : 0);
      layout_append_line(b, x, y + (int)i * line_height, size, font, weight, italic,
                         color, label + line.start, (int)(line.end - line.start));
      AppText *paint = &b->scene.text[b->scene.ntext - 1];
      paint->letter_spacing = st->letter_spacing;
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
    b->scene.button[face].label = NULL;
    const unsigned flags = st->flags;
    const unsigned char align = st->text_align;
    if (!(flags & STYLE_TEXT_ALIGN)) {
      st->flags |= STYLE_TEXT_ALIGN;
      st->text_align = 1;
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
    b->scene.button[face].label = NULL;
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
