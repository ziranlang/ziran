#include "internal.h"
#include "../tree.h"
#include "../labels.h"
#include "../selection.h"
#include "../css/css.h"
#include <stdint.h>
#include "../../../modules/text/case.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../../platform/compat.h"

/* Encode one code point; returns the byte count. */
static int encode_utf8(char *out, uint32_t point) {
  if (point < 0x80) {
    out[0] = (char)point;
    return 1;
  }
  if (point < 0x800) {
    out[0] = (char)(0xc0 | (point >> 6));
    out[1] = (char)(0x80 | (point & 0x3f));
    return 2;
  }
  if (point < 0x10000) {
    out[0] = (char)(0xe0 | (point >> 12));
    out[1] = (char)(0x80 | ((point >> 6) & 0x3f));
    out[2] = (char)(0x80 | (point & 0x3f));
    return 3;
  }
  out[0] = (char)(0xf0 | (point >> 18));
  out[1] = (char)(0x80 | ((point >> 12) & 0x3f));
  out[2] = (char)(0x80 | ((point >> 6) & 0x3f));
  out[3] = (char)(0x80 | (point & 0x3f));
  return 4;
}

/* Uppercase can expand to several UTF-16 units (lowercase sharp s becomes
 * "SS"); encode every unit so the mapping stays exact. */
static int upper_write(char *out, uint32_t point) {
  uint16_t units[3];
  size_t length = zx_text_write_case(units, point, 1);
  int used = 0;
  for (size_t i = 0; i < length;) {
    uint32_t mapped = zx_text_next_point(units, length, &i);
    used += encode_utf8(out + used, mapped);
  }
  return used;
}

/* ASCII and Latin-1 lowercase mappings; other scripts pass through. */
static uint32_t lower_point(uint32_t point) {
  if (point >= 'A' && point <= 'Z') {
    return point + 32;
  }
  if (point >= 0xc0 && point <= 0xde && point != 0xd7) {
    return point + 32;
  }
  return point;
}

/* Case mapping can expand one input code point into several output bytes. */
static char *transform_text(const char *source, int mode) {
  char *text = malloc(strlen(source) * 3 + 4);
  if (!text) {
    bundle_fatal("cannot allocate transformed text");
  }
  size_t used = 0;
  for (size_t at = 0; source[at]; at++) {
    uint32_t point = (unsigned char)source[at];
    size_t extra = 0;
    if (point >= 0xf0) {
      point = ((point & 0x07) << 18) | ((source[at + 1] & 0x3f) << 12) |
              ((source[at + 2] & 0x3f) << 6) | (source[at + 3] & 0x3f);
      extra = 3;
    } else if (point >= 0xe0) {
      point = ((point & 0x0f) << 12) | ((source[at + 1] & 0x3f) << 6) |
              (source[at + 2] & 0x3f);
      extra = 2;
    } else if (point >= 0xc0) {
      point = ((point & 0x1f) << 6) | (source[at + 1] & 0x3f);
      extra = 1;
    }
    at += extra;
    int word_start = mode == TEXT_TRANSFORM_CAPITALIZE &&
                     (used == 0 || (unsigned char)text[used - 1] == ' ');
    if (mode == TEXT_TRANSFORM_UPPERCASE ||
        (mode == TEXT_TRANSFORM_CAPITALIZE && word_start)) {
      used += (size_t)upper_write(text + used, point);
    } else if (mode == TEXT_TRANSFORM_LOWERCASE) {
      used += (size_t)encode_utf8(text + used, lower_point(point));
    } else {
      used += (size_t)encode_utf8(text + used, point);
    }
  }
  text[used] = 0;
  return text;
}

static char *copy_text(const char *source) {
  char *text = strdup(source);
  if (!text) {
    bundle_fatal("cannot allocate layout text");
  }
  return text;
}

void layout_append_line(Bundle *b, int x, int y, float size, int font, int weight,
                        int italic, unsigned long color, const char *line, int len) {
  char *buf;

  if (b->nlines >= MAX_TEXT + MAX_BUTTON) {
    bundle_fatal("too many wrapped lines");
  }
  if (len < 0) {
    bundle_fatal("invalid line length");
  }
  buf = malloc((size_t)len + 1);
  if (!buf) {
    bundle_fatal("cannot allocate text line");
  }
  b->linepool[b->nlines++] = buf;
  memcpy(buf, line, (size_t)len);
  buf[len] = 0;
  layout_add_text(b, x, y, size, font, weight, italic, color, buf);
}

LayoutLine layout_line(TextFont font, int height) {
  if (css_is_page()) {
    const PlatformFontMetrics m =
        platform_font_metrics(font.font, font.size, font.weight, font.italic);
    const int letters = m.ascent + m.descent;
    const int line = height < 0 ? letters + m.gap : height;
    const int above = (int)floorf((float)(line - letters) / 2);
    const int base = above + m.ascent;
    return (LayoutLine){line, above, letters, base - m.baseline, base};
  }
  const int letters =
      platform_text_height(font.font, font.size, font.weight, font.italic);
  const int line = height < 0 ? letters + 2 : height;
  const int above = (line - letters) / 2;
  return (LayoutLine){line, above, letters, above, -1};
}

/* The declared line height in pixels, or -1 for `normal`. */
static int declared_line(const Style *s, float size) {
  return (s->flags & STYLE_LINE_HEIGHT) && s->line_height >= 0
             ? (int)lroundf(s->line_height * (s->line_height_relative ? size : 1))
             : -1;
}

int layout_line_height(const Style *s, float size, int font, int weight, int italic) {
  const int declared = declared_line(s, size);
  return declared >= 0
             ? declared
             : layout_line((TextFont){font, size, weight, italic, 0}, -1).height;
}

int layout_field_line(const Style *s, TextFont font) {
  const int declared = declared_line(s, font.size);
  const LayoutLine normal = layout_line(font, -1);
  return declared >= 0 ? declared : css_is_page() ? normal.height : normal.letters;
}

typedef struct {
  unsigned long background;
  unsigned decoration;
  int owner, object, height, placed;
  int select; /* 0, 1, or 2 and the element that is selected as a whole. */
  LayoutMark from, to;
} InlineMeta;

typedef struct {
  TextRun *items;
  InlineMeta *meta;
  size_t count, capacity;
} InlineRuns;

static void append_run(InlineRuns *runs, size_t end, TextFont font, unsigned long color,
                       InlineMeta meta) {
  if (runs->count) {
    TextRun *previous = &runs->items[runs->count - 1];
    TextFont f = previous->font;
    if (f.font == font.font && f.size == font.size && f.weight == font.weight &&
        f.italic == font.italic && f.spacing == font.spacing &&
        previous->color == color && !meta.object &&
        !runs->meta[runs->count - 1].object &&
        previous->decoration == meta.decoration &&
        runs->meta[runs->count - 1].owner == meta.owner &&
        runs->meta[runs->count - 1].select == meta.select &&
        runs->meta[runs->count - 1].background == meta.background) {
      previous->end = end;
      return;
    }
  }
  if (runs->count == runs->capacity) {
    size_t capacity = runs->capacity ? runs->capacity * 2 : 8;
    TextRun *items = realloc(runs->items, capacity * sizeof *items);
    runs->meta = realloc(runs->meta, capacity * sizeof *runs->meta);
    if (!items || !runs->meta) {
      bundle_fatal("cannot allocate inline text runs");
    }
    runs->items = items;
    runs->capacity = capacity;
  }
  runs->meta[runs->count] = meta;
  runs->items[runs->count++] = (TextRun){end, font, color, meta.decoration, 0};
}

/* The lines at the text of NODE: its own, and those of what it is a block in. */
static unsigned layout_decoration(const Bundle *b, const Node *node) {
  for (unsigned lines = 0;; node = &b->node[node->parent]) {
    const Style *style = &b->style[node->style_id];
    lines |= style->decoration;
    if (node->parent < 0 || node->inline_object || style->inline_box ||
        layout_out_of_flow(style)) {
      return lines;
    }
  }
}

static int run_select(const Bundle *b, int index, int outer) {
  int value = b->style[b->node[index].style_id].user_select;
  return value == USER_SELECT_NONE  ? 0
         : value != USER_SELECT_ALL ? 1
         : outer > 1                ? outer
                                    : index + 2;
}

static void collect_runs(Bundle *b, const Node *node, InlineRuns *runs, size_t start,
                         TextFont font, unsigned long color, InlineMeta meta) {
  size_t at = start;
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (!child->inline_offset || (!child->inline_object && !child->text_length) ||
        layout_line_break(child)) {
      continue;
    }
    size_t offset = start + child->inline_offset - 1;
    if (at < offset) {
      append_run(runs, offset, font, color, meta);
    }
    const Style *style = &b->style[child->style_id];
    int margin, padding;
    float size; /* a heading that is inline keeps its own */
    layout_elem_defaults(child->tag, &margin, &padding, &size);
    TextFont child_font = {
        (style->flags & STYLE_FONT) ? style->font : font.font,
        (style->flags & STYLE_SIZE) ? style->size
        : size                      ? size
                                    : font.size,
        (style->flags & STYLE_WEIGHT) ? style->weight : font.weight,
        (style->flags & STYLE_ITALIC) ? style->italic : font.italic,
        (style->flags & STYLE_LETTER_SPACING) ? style->letter_spacing : font.spacing,
    };
    InlineMeta next = meta;
    if ((style->flags & STYLE_BG) && style->bg != STYLE_TRANSPARENT) {
      next.background = style->bg;
    }
    next.decoration |= style->decoration;
    next.select = run_select(b, node->kids[i], meta.select);
    if (next.select != meta.select || child->event != 0xffff ||
        ui_node_web_link(child) || label_target(b, node->kids[i]) >= 0) {
      next.owner = node->kids[i];
    }
    if (child->inline_object) {
      next.object = node->kids[i] + 1;
      append_run(runs, offset + 3, child_font, color, next);
    } else {
      collect_runs(b, child, runs, offset, child_font,
                   (style->flags & STYLE_COLOR) ? style->color : color, next);
    }
    at = offset + (child->inline_object ? 3 : child->text_length);
  }
  if (at < start + node->text_length) {
    append_run(runs, start + node->text_length, font, color, meta);
  }
}

static int line_height(const Style *style, TextFont font) {
  return layout_line_height(style, font.size, font.font, font.weight, font.italic);
}

/* Apply white-space in place: br elements and the line breaks that count become
 * "\n", the spaces around them go, and other runs of white space become one space.
 * That keeps inline run boundaries in the same coordinate space as the rendered
 * text. The node's original value remains intact. */
static void apply_white_space(char *text, InlineRuns *runs, int white_space) {
  const int spaces =
      white_space == WHITE_SPACE_PRE || white_space == WHITE_SPACE_PRE_WRAP;
  const int breaks = spaces || white_space == WHITE_SPACE_PRE_LINE;
  const size_t separator = strlen(TEXT_LINE_BREAK);
  size_t written = 0, run = 0;
  for (size_t at = 0; text[at]; at++) {
    char c = text[at];
    if ((breaks && c == '\n') || !strncmp(text + at, TEXT_LINE_BREAK, separator)) {
      at += c == '\n' ? 0 : separator - 1;
      written -= !spaces && written && text[written - 1] == ' ';
      text[written++] = '\n';
    } else if (spaces ||
               !(c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f')) {
      text[written++] = c;
    } else if (written && text[written - 1] != ' ' && text[written - 1] != '\n') {
      text[written++] = ' ';
    }
    while (run < runs->count && runs->items[run].end <= at + 1) {
      runs->items[run++].end = written;
    }
  }
  written -= !spaces && written && text[written - 1] == ' ';
  text[written] = 0;
  for (size_t i = 0; i < runs->count; i++) {
    if (runs->items[i].end > written) {
      runs->items[i].end = written;
    }
  }
}

/* Whether apply_white_space() can change a text. */
static int adapts_spaces(const char *text, int white_space) {
  return (white_space != WHITE_SPACE_PRE && white_space != WHITE_SPACE_PRE_WRAP) ||
         strstr(text, TEXT_LINE_BREAK);
}

/* Only breaks in the text itself end the lines of a box as wide as it likes. */
static TextBreakMode maximum_mode(const char *text) {
  return strchr(text, '\n') ? TEXT_HARD_BREAKS : TEXT_SINGLE_LINE;
}

/* How the lines of TEXT break. White space is applied to it already. */
TextBreakMode layout_break_mode(const Style *style, const char *text) {
  if (style->white_space == WHITE_SPACE_PRE) {
    return TEXT_HARD_BREAKS;
  }
  if (style->white_space == WHITE_SPACE_NOWRAP) {
    return maximum_mode(text);
  }
  int mode = TEXT_WRAP;
  if (!style->overflow_wrap && style->word_break != WORD_BREAK_WORD) {
    mode |= TEXT_KEEP_WORDS;
  }
  if (style->word_break == WORD_BREAK_ALL) {
    mode |= TEXT_BREAK_ALL;
  } else if (style->word_break == WORD_BREAK_KEEP_ALL) {
    mode |= TEXT_KEEP_ALL;
  }
  return (TextBreakMode)mode;
}

char *layout_styled_text(const Node *node, const Style *style) {
  const char *source = node->text ? node->text : "";
  char *text = style->text_transform ? transform_text(source, style->text_transform)
                                     : copy_text(source);
  if (adapts_spaces(text, style->white_space)) {
    apply_white_space(text, &(InlineRuns){0}, style->white_space);
  }
  return text;
}

/* How lines break when a box gets as narrow as its contents allow. */
static TextBreakMode minimum_mode(const Style *style, const char *text) {
  TextBreakMode mode = layout_break_mode(style, text);
  if ((mode & TEXT_WRAP) && style->overflow_wrap == OVERFLOW_WRAP_BREAK_WORD) {
    /* It splits a word only once the box has its width. */
    mode |= TEXT_KEEP_WORDS;
  }
  return mode;
}

int layout_text_minimum(const Node *node, const Style *style, TextFont font) {
  char *text = layout_styled_text(node, style);
  int width = text_layout_minimum(text, minimum_mode(style, text), font, NULL, 0);
  free(text);
  return width;
}

int layout_text_width(const Node *node, const Style *style, TextFont font) {
  const char *plain = node->text ? node->text : "";
  if (!style->html && !style->text_transform && !strchr(plain, '\n') &&
      !strstr(plain, TEXT_LINE_BREAK)) {
    return text_font_width(font, plain);
  }
  char *text = layout_styled_text(node, style);
  int width = text_layout_minimum(text, maximum_mode(text), font, NULL, 0);
  free(text);
  return width;
}

/* Find a fitting UTF-8 boundary without measuring every growing prefix. */
static size_t fitting_end(TextLayout *layout, TextLine line, int width) {
  size_t low = line.start, high = line.end;
  while (low < high) {
    size_t mid = low + (high - low + 1) / 2;
    while (mid < line.end && ((unsigned char)layout->text[mid] & 0xc0) == 0x80) {
      mid++;
    }
    if (text_layout_width(layout, line.start, mid) <= width) {
      low = mid;
    } else {
      do {
        mid--;
      } while (mid > low && ((unsigned char)layout->text[mid] & 0xc0) == 0x80);
      high = mid;
    }
  }
  return low;
}

/* The line that the texts and boxes from START to END share: as high as the highest
 * one, and in a page as all texts need on one baseline. */
static LayoutLine shared_line(const Style *style, TextFont font, const InlineRuns *runs,
                              const TextLayout *layout, size_t start, size_t end) {
  LayoutLine line = layout_line(font, line_height(style, font));
  if (!runs->count || start >= end) {
    return line;
  }
  int text = line.height, boxes = 0;
  const size_t last = text_layout_run(layout, end - 1);
  for (size_t i = text_layout_run(layout, start); i <= last; i++) {
    const TextFont own = runs->items[i].font;
    const LayoutLine other = layout_line(own, line_height(style, own));
    if (line.base >= 0) {
      const int below = text - line.base, needed = other.height - other.base;
      line.base = other.base > line.base ? other.base : line.base;
      text = line.base + (needed > below ? needed : below);
    } else {
      text = other.height > text ? other.height : text;
    }
    if (runs->meta[i].object && runs->meta[i].height > boxes) {
      boxes = runs->meta[i].height;
    }
  }
  line.height = boxes > text ? boxes : text;
  if (line.base >= 0) {
    line.base += (line.height - text) / 2;
  }
  return line;
}

/* Where a text in FONT stands in LINE. */
static LayoutLine line_text(LayoutLine line, TextFont font) {
  LayoutLine text = layout_line(font, line.height);
  if (line.base >= 0) {
    const int down = line.base - text.base;
    text.above += down;
    text.top += down;
  }
  return text;
}

static void paint_run(Bundle *b, int x, int y, const char *text, size_t length,
                      TextFont font, unsigned long color, unsigned lines,
                      const Style *style) {
  layout_append_line(b, x, y, font.size, font.font, font.weight, font.italic, color,
                     text, (int)length);
  b->scene.text[b->scene.ntext - 1].letter_spacing = font.spacing;
  /* Text decoration draws with the text color unless a color is declared. */
  if (lines) {
    b->scene.text[b->scene.ntext - 1].decoration = lines;
    b->scene.text[b->scene.ntext - 1].decoration_color =
        style && (style->decoration_color_set || style->decoration_color)
            ? style->decoration_color
            : color;
  }
}

/* The text of NODE from START to END as its lines show it, with its RUNS: parts in
 * another font or color, and boxes. Free it unless it is the text of the node. */
static char *flow_text(Bundle *b, const Node *node, size_t start, size_t end,
                       TextFont font, unsigned long color, InlineRuns *runs) {
  const Style *style = &b->style[node->style_id];
  /* Ordinary paragraphs can borrow node text until paint_run copies the lines. */
  char *source = node->text;
  if (start || end != node->text_length) {
    source = strndup(node->text + start, end - start);
    if (!source) {
      bundle_fatal("cannot allocate flow text");
    }
  }
  char *text = source;
  if (style->text_transform != TEXT_TRANSFORM_NONE) {
    text = transform_text(source, style->text_transform);
  } else if (adapts_spaces(source, style->white_space)) {
    text = strdup(source);
    if (!text) {
      bundle_fatal("cannot allocate layout text");
    }
  }
  if (source != node->text && text != source) {
    free(source);
  }
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (child->inline_offset && (child->inline_object || child->text_length)) {
      collect_runs(b, node, runs, 0, font, color,
                   (InlineMeta){.background = STYLE_TRANSPARENT,
                                .owner = -1,
                                .select = run_select(b, (int)(node - b->node), 0),
                                .decoration = layout_decoration(b, node)});
      break;
    }
  }
  /* Inline runs use offsets in the full parent text. Clip them to this
   * anonymous line box without changing the retained element tree. */
  size_t used = 0, previous = 0;
  for (size_t i = 0; i < runs->count; i++) {
    size_t next = runs->items[i].end;
    if (next > start && previous < end) {
      runs->items[used] = runs->items[i];
      runs->items[used].end = (next < end ? next : end) - start;
      runs->meta[used++] = runs->meta[i];
    }
    previous = next;
  }
  runs->count = used;
  if (text != node->text) {
    apply_white_space(text, runs, style->white_space);
  }
  return text;
}

void layout_text_runs(Bundle *b, int index, size_t start, size_t end,
                      void (*take)(void *, const LayoutTextRun *), void *context) {
  const Node *node = &b->node[index];
  if (!node->text || start >= end || end > node->text_length) {
    return;
  }
  InlineRuns runs = {0};
  char *text = flow_text(b, node, start, end, (TextFont){0}, 0, &runs);
  size_t length = strlen(text);
  /* A break at the end only ends its line. */
  length -= length && text[length - 1] == '\n';
  LayoutTextRun run = {
      .owner = index, .object = -1, .part = start, .to = length, .text = text};
  if (!runs.count) {
    int select = run_select(b, index, 0);
    run.select = select != 0;
    run.whole = select > 1 ? select - 2 : -1;
    take(context, &run);
  }
  for (size_t i = 0; i < runs.count; i++) {
    int select = runs.meta[i].select;
    run.object = runs.meta[i].object - 1;
    run.select = select != 0;
    run.whole = select > 1 ? select - 2 : -1;
    run.to = runs.items[i].end < length ? runs.items[i].end : length;
    take(context, &run);
    run.from = run.to;
  }
  free(runs.meta);
  free(runs.items);
  if (text != node->text) {
    free(text);
  }
}

/* Whether a child ends the line before it: it is a block in the flow. */
int layout_breaks_line(Bundle *b, int index) {
  const Node *child = &b->node[index];
  int kind = layout_node_kind(b, child);
  return !(child->inline_object && child->inline_offset) &&
         layout_node_visible(b, index) && kind != ELEM_INLINE && kind != ELEM_NONE &&
         !layout_out_of_flow(&b->style[child->style_id]);
}

static int range_width(Bundle *b, const Node *node, size_t start, size_t end,
                       int available, TextFont font, int sizing) {
  if (start >= end || end > node->text_length) {
    return 0;
  }
  const Style *style = &b->style[node->style_id];
  InlineRuns runs = {0};
  char *text = flow_text(b, node, start, end, font, 0, &runs);
  for (size_t i = 0; i < runs.count; i++) {
    if (runs.meta[i].object) {
      int width =
          layout_preferred_width(b, runs.meta[i].object - 1, available, font.size,
                                 font.font, font.weight, font.italic, sizing);
      runs.items[i].box_width = width > 0 ? width : -1;
    }
  }
  int width = text_layout_minimum(
      text, sizing & SIZE_MINIMUM ? minimum_mode(style, text) : maximum_mode(text),
      font, runs.items, runs.count);
  free(runs.meta);
  free(runs.items);
  if (text != node->text) {
    free(text);
  }
  return width;
}

/* The longest line that the direct text and inline elements of NODE make between its
 * blocks. */
int layout_lines_width(Bundle *b, const Node *node, int available, TextFont font,
                       int sizing) {
  int widest = 0;
  size_t start = 0;
  for (int i = 0; node->text_length && i <= node->nkids; i++) {
    size_t end = node->text_length;
    if (i < node->nkids) {
      if (!layout_breaks_line(b, node->kids[i])) {
        continue;
      }
      end = b->node[node->kids[i]].parent_text_offset;
    }
    int width = range_width(b, node, start, end, available, font, sizing);
    widest = width > widest ? width : widest;
    start = end;
  }
  return widest;
}

/* How many lines STYLE shows of a text, or 0 for all. */
static size_t shown_lines(const Style *style) {
  return style->clamp_kind == CLAMP_OLD && !(style->old_box && style->old_vertical)
             ? 0
             : style->line_clamp;
}

int layout_node_text_range(Bundle *b, Node *node, size_t start, size_t end, int width,
                           const LayoutBox *box) {
  int y = box->content_y;
  if (!node->text || start == end) {
    return y + (box->first_line_advance
                    ? layout_line_height(&b->style[node->style_id], box->size,
                                         box->font, box->weight, box->italic)
                    : 0);
  }
  if (start > end || end > node->text_length) {
    bundle_fatal("invalid flow text range");
  }
  const size_t part = start;
  const Style *style = &b->style[node->style_id];
  TextFont font = {box->font, box->size, box->weight, box->italic,
                   style->letter_spacing};
  InlineRuns runs = {0};
  char *text = flow_text(b, node, start, end, font, box->color, &runs);
  TextBreakMode mode = layout_break_mode(style, text);
  const unsigned lines = layout_decoration(b, node);
  if (!*text && (style->white_space == WHITE_SPACE_NORMAL ||
                 style->white_space == WHITE_SPACE_NOWRAP)) {
    free(runs.meta);
    free(runs.items);
    free(text);
    return y;
  }
  for (size_t i = 0; i < runs.count; i++) {
    InlineMeta *meta = &runs.meta[i];
    if (meta->object) {
      int index = meta->object - 1;
      Node *child = &b->node[index];
      int available = layout_fitted_width(b, index, width, box->size, box->font,
                                          box->weight, box->italic);
      /* Replaced images resolve percentages against the containing line,
       * not against their already-resolved preferred width a second time. */
      if (layout_node_kind(b, child) == ELEM_IMG) {
        available = width;
      }
      meta->from = layout_scene_mark(b);
      meta->height = layout_node(b, index, 0, 0, available, box->color, box->size,
                                 box->font, box->weight, box->italic);
      meta->to = layout_scene_mark(b);
      const Style *child_style = &b->style[child->style_id];
      int dm, dp;
      float ds;
      layout_elem_defaults(child->tag, &dm, &dp, &ds);
      int margin = (child_style->flags & STYLE_MARGIN) ? child_style->margin[1] : dm;
      int advance = child->x + child->w + margin;
      runs.items[i].box_width = advance > 0 ? advance : -1;
    } else if (meta->owner >= 0) {
      b->node[meta->owner].w = b->node[meta->owner].h = 0;
    }
  }
  TextLayout layout;
  text_layout_init_flow(&layout, text, width, mode, font, runs.items, runs.count,
                        box->first_line_advance);
  size_t shown = !start && end == node->text_length ? shown_lines(style) : 0;
  shown = shown && shown < layout.count ? shown : layout.count;
  int keeps = style->white_space == WHITE_SPACE_PRE ||
              style->white_space == WHITE_SPACE_PRE_WRAP;
  for (size_t i = 0; i < shown; i++) {
    TextLine line = layout.lines[i];
    int cut = i + 1 == shown && shown < layout.count && style->clamp_kind != CLAMP_BARE;
    /* The spaces at which a line wrapped stay in it for copying, but take no room. */
    int wrapped = i + 1 < layout.count && line.next == line.end;
    size_t words = line.end;
    while ((wrapped || !keeps) && words > line.start && text[words - 1] == ' ') {
      words--;
    }
    if (cut && !keeps) {
      line.end = words;
    }
    int advance_first = i ? 0 : box->first_line_advance;
    int x = box->content_x + advance_first;
    int line_width = width - advance_first;
    int ellipsis = style->text_overflow == TEXT_OVERFLOW_ELLIPSIS &&
                   style->overflow_x != OVERFLOW_VISIBLE;
    int text_width = (style->text_align || ellipsis || cut)
                         ? text_layout_width(&layout, line.start, words)
                         : 0;
    ellipsis = cut || (ellipsis && text_width > line_width);
    /* Truncation changes paint, not the line box's original font metrics. */
    const LayoutLine shared =
        shared_line(style, font, &runs, &layout, line.start, line.end);
    const int height = shared.height, top = line_text(shared, font).top;
    int marker_width = ellipsis ? text_font_width(font, "…") : 0;
    if (ellipsis) {
      line.end = fitting_end(&layout, line, line_width - marker_width);
      text_width = text_layout_width(&layout, line.start, line.end);
    }
    if (style->text_align) {
      int spare = line_width - text_width - marker_width;
      if (ellipsis && spare < 0) {
        spare = 0;
      }
      x += style->text_align == 1 ? spare / 2 : spare;
    }
    int marker_x = x + text_width;
    if (!runs.count) {
      ui_selection_piece(b, (int)(node - b->node), start, text, line.start,
                         line.end - line.start, x, y, height, top, font);
      paint_run(b, x, y + top, text + line.start, line.end - line.start, font,
                box->color, lines, style);
    } else if (line.start < line.end) {
      size_t first = text_layout_run(&layout, line.start);
      size_t last = text_layout_run(&layout, line.end - 1);
      size_t start = line.start;
      for (size_t j = first; j <= last; j++) {
        const TextRun *run = &runs.items[j];
        size_t end = run->end < line.end ? run->end : line.end;
        InlineMeta *meta = &runs.meta[j];
        unsigned long background = meta->background;
        int advance = j < last || background != STYLE_TRANSPARENT || meta->owner >= 0 ||
                              meta->object
                          ? text_layout_width(&layout, start, end)
                          : 0;
        if (meta->object) {
          int dy = y + height - meta->height;
          layout_scene_shift(b, meta->from, meta->to, x, dy);
          layout_shift_nodes(b, meta->object - 1, x, dy);
          meta->placed = 1;
          Node *owner = meta->owner >= 0 ? &b->node[meta->owner] : NULL;
          if (owner && (owner->event != 0xffff || ui_node_web_link(owner))) {
            layout_add_button(b, x, dy, advance, meta->height, 0, NULL, owner->event,
                              meta->owner, 9, 0, 0, 0, 0, 0, 0, 0);
          }
          x += advance;
          start = end;
          continue;
        }
        const LayoutLine place = line_text(shared, run->font);
        if (advance > 0 && background != STYLE_TRANSPARENT) {
          layout_add_rect(b, x, y + place.above, advance, place.letters, background, 0,
                          0, 0);
        }
        ui_selection_piece(b, (int)(node - b->node), part, text, start, end - start, x,
                           y, height, place.top, run->font);
        paint_run(b, x, y + place.top, text + start, end - start, run->font, run->color,
                  run->decoration, NULL);
        if (meta->owner >= 0 && advance > 0) {
          Node *owner = &b->node[meta->owner];
          if (owner->event != 0xffff || ui_node_web_link(owner)) {
            layout_add_button(b, x, y, advance, height, 0, NULL, owner->event,
                              meta->owner, 9, 0, 0, 0, 0, 0, 0, 0);
          }
          if (label_target(b, meta->owner) >= 0) {
            layout_add_button(b, x, y, advance, height, 0, NULL, 0, meta->owner, 7, 0,
                              0, 0, 0, 0, 0, 0);
          }
          if (!owner->h) {
            owner->x = x;
            owner->y = y;
            owner->w = advance;
            owner->h = height;
          } else {
            int left = owner->x < x ? owner->x : x;
            int right =
                owner->x + owner->w > x + advance ? owner->x + owner->w : x + advance;
            owner->x = left;
            owner->w = right - left;
            owner->h = y + height - owner->y;
          }
        }
        x += advance;
        start = end;
      }
    }
    if (ellipsis) {
      paint_run(b, marker_x, y + top, "…", strlen("…"), font, box->color, lines, style);
    }
    y += height;
  }
  text_layout_dispose(&layout);
  for (size_t i = 0; i < runs.count; i++) {
    InlineMeta *meta = &runs.meta[i];
    if (meta->object && !meta->placed) {
      /* Ellipsis can omit an already measured object. Exclude its paint
       * and hit regions from the viewport rather than leaving them at origin. */
      layout_scene_shift(b, meta->from, meta->to, -1000000, -1000000);
      layout_shift_nodes(b, meta->object - 1, -1000000, -1000000);
    }
  }
  free(runs.meta);
  free(runs.items);
  if (text != node->text) {
    free(text);
  }
  return y;
}

int layout_node_text(Bundle *b, Node *node, int width, const LayoutBox *box) {
  return layout_node_text_range(b, node, 0, node->text_length, width, box);
}
