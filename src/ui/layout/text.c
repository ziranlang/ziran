#include "internal.h"
#include "../tree.h"
#include "../labels.h"
#include "../selection.h"
#include "../bidi.h"
#include "../css/border.h"
#include "../css/css.h"
#include "../decoration.h"
#include <limits.h>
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

/* Adds a TEXT that the scene frees. */
static void add_line(Bundle *b, int x, int y, TextFont font, unsigned long color,
                     char *text) {
  if (b->nlines >= MAX_TEXT + MAX_BUTTON) {
    bundle_fatal("too many wrapped lines");
  }
  app_room(&b->scene, APP_ROOM_LINE, b->nlines + 1);
  b->linepool[b->nlines++] = text;
  layout_add_text(b, x, y, font.size, font.font, font.weight, font.italic, color, text);
}

void layout_append_line(Bundle *b, int x, int y, float size, int font, int weight,
                        int italic, unsigned long color, const char *line, int len) {
  char *buf;

  if (len < 0) {
    bundle_fatal("invalid line length");
  }
  buf = malloc((size_t)len + 1);
  if (!buf) {
    bundle_fatal("cannot allocate text line");
  }
  memcpy(buf, line, (size_t)len);
  buf[len] = 0;
  add_line(b, x, y, (TextFont){font, size, weight, italic, 0}, color, buf);
}

void layout_paint_row(Bundle *b, TextLayout *layout, size_t row, int x, int y,
                      unsigned long color) {
  size_t count, lead;
  const TextPiece *pieces = text_layout_row_pieces(layout, row, &count);
  for (size_t i = 0; i < count; i++) {
    const TextPiece *piece = &pieces[i];
    const size_t run = text_layout_run(layout, piece->start);
    const TextRun part = run < layout->run_count
                             ? layout->runs[run]
                             : (TextRun){.font = layout->font, .color = color};
    add_line(b, x + piece->x, y, part.font, part.color,
             text_layout_drawn(layout, piece->start, piece->end, piece->rtl, &lead));
    AppText *text = &b->scene.text[b->scene.ntext - 1];
    text->letter_spacing = part.font.spacing;
    text->decoration = part.decoration & DECORATION_LINES ? part.decoration : 0;
    text->decoration_color = part.color;
  }
}

void layout_label(Bundle *b, const Style *style, const char *text, TextFont font,
                  AppClip room, int inset, int y, unsigned long color) {
  TextLayout layout;
  text_layout_init(&layout, text, INT_MAX / 4, 0, font);
  text_layout_direct(&layout, css_text_base(style), NULL, 0);
  const int first = b->scene.ntext;
  const int x = style->text_direction && room.w
                    ? room.x + room.w - inset - text_layout_row_width(&layout, 0)
                    : room.x + inset;
  layout_paint_row(b, &layout, 0, x, y, style_text_fill(style, color));
  for (int i = first; room.w && i < b->scene.ntext; i++) {
    AppText *part = &b->scene.text[i];
    part->clip_x = room.x;
    part->clip_y = room.y;
    part->clip_w = room.w;
    part->clip_h = room.h;
  }
  text_layout_dispose(&layout);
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
  const Style *lined; /* Whose lines these are, or NULL. */
  int owner, object, height, placed;
  int select; /* 0, 1, or 2 and the element that is selected as a whole. */
  int frame;  /* See TextRun. */
  LayoutMark from, to;
} InlineMeta;

typedef struct {
  TextRun *items;
  InlineMeta *meta;
  size_t count, capacity;
  TextFrame *frames;
  int frame_count, whole; /* The frame around all text. */
} InlineRuns;

static void dispose_runs(InlineRuns *runs) {
  free(runs->meta);
  free(runs->items);
  free(runs->frames);
}

static int add_frame(InlineRuns *runs, int around, unsigned opens) {
  runs->frames =
      realloc(runs->frames, (size_t)(runs->frame_count + 1) * sizeof *runs->frames);
  if (!runs->frames) {
    bundle_fatal("cannot allocate inline text runs");
  }
  runs->frames[runs->frame_count++] = (TextFrame){around, (unsigned char)opens};
  return runs->frame_count;
}

/* What an inline element in the frame AROUND does to the direction of its text. */
static int inline_frame(InlineRuns *runs, const Style *style, int around) {
  const int rtl = style->text_direction, kind = style->unicode_bidi;
  if (kind == UNICODE_BIDI_NORMAL) {
    return around;
  }
  if (kind == UNICODE_BIDI_EMBED) {
    return add_frame(runs, around, rtl ? BIDI_RLE : BIDI_LRE);
  }
  if (kind != UNICODE_BIDI_OVERRIDE) {
    around = add_frame(runs, around,
                       kind == UNICODE_BIDI_PLAINTEXT ? BIDI_FSI
                       : rtl                          ? BIDI_RLI
                                                      : BIDI_LRI);
  }
  return kind == UNICODE_BIDI_OVERRIDE || kind == UNICODE_BIDI_ISOLATE_OVERRIDE
             ? add_frame(runs, around, rtl ? BIDI_RLO : BIDI_LRO)
             : around;
}

/* The frame around all text of a block. */
static int block_frame(InlineRuns *runs, const Style *style) {
  return style->unicode_bidi == UNICODE_BIDI_OVERRIDE ||
                 style->unicode_bidi == UNICODE_BIDI_ISOLATE_OVERRIDE
             ? add_frame(runs, 0, style->text_direction ? BIDI_RLO : BIDI_LRO)
             : 0;
}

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
        runs->meta[runs->count - 1].lined == meta.lined &&
        runs->meta[runs->count - 1].owner == meta.owner &&
        runs->meta[runs->count - 1].select == meta.select &&
        runs->meta[runs->count - 1].frame == meta.frame &&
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
  runs->items[runs->count++] =
      (TextRun){end, font, color, meta.decoration, 0, meta.frame};
}

/* The lines at the text of NODE: its own, and those of what it is a block in. */
static unsigned layout_decoration(const Bundle *b, const Node *node) {
  for (unsigned lines = 0;; node = &b->node[node->parent]) {
    const Style *style = &b->style[node->style_id];
    lines = decoration_with(style->decoration, lines);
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

/* What a text that shrinks does to the sizes that elements inside it set. */
static float shrunk = 1;

static void collect_runs(Bundle *b, const Node *node, InlineRuns *runs, size_t start,
                         TextFont font, unsigned long color, InlineMeta meta) {
  unsigned long fill = style_text_fill(&b->style[node->style_id], color);
  size_t at = start;
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (!child->inline_offset || (!child->inline_object && !child->text_length) ||
        layout_line_break(child)) {
      continue;
    }
    size_t offset = start + child->inline_offset - 1;
    if (at < offset) {
      append_run(runs, offset, font, fill, meta);
    }
    const Style *style = &b->style[child->style_id];
    int margin, padding;
    float size; /* a heading that is inline keeps its own */
    layout_elem_defaults(child->tag, &margin, &padding, &size);
    TextFont child_font = {
        (style->flags & STYLE_FONT) ? style->font : font.font,
        (style->flags & STYLE_SIZE) ? style->size * shrunk
        : size                      ? size * shrunk
                                    : font.size,
        (style->flags & STYLE_WEIGHT) ? style->weight : font.weight,
        (style->flags & STYLE_ITALIC) ? style->italic : font.italic,
        (style->flags & STYLE_LETTER_SPACING) ? style->letter_spacing : font.spacing,
    };
    InlineMeta next = meta;
    if ((style->flags & STYLE_BG) && style->bg != STYLE_TRANSPARENT) {
      next.background = style->bg;
    }
    next.decoration = decoration_with(next.decoration, style->decoration);
    if (style->decoration & DECORATION_LINES) {
      next.lined = style;
    }
    next.frame =
        child->inline_object ? meta.frame : inline_frame(runs, style, meta.frame);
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
    append_run(runs, start + node->text_length, font, fill, meta);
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
  if (style->balanced) {
    mode |= TEXT_BALANCE;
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

/* Leaves the part of a piece that is at most WIDTH wide: its first characters, or its
 * LAST ones. Doesn't measure every growing part. */
static void fit_piece(TextLayout *layout, TextPiece *piece, int width, int last) {
  size_t *cut = last ? &piece->start : &piece->end;
  size_t fits = last ? piece->end : piece->start, not = *cut;
  for (;;) {
    const size_t low = fits < not ? fits : not, high = fits < not ? not : fits;
    size_t mid = low + (high - low) / 2;
    while (mid > low && ((unsigned char)layout->text[mid] & 0xc0) == 0x80) {
      mid--;
    }
    while (mid <= low || (mid < high && (layout->text[mid] & 0xc0) == 0x80)) {
      mid++;
    }
    if (mid >= high) {
      break;
    }
    *cut = mid;
    if (text_layout_width(layout, piece->start, piece->end) <= width) {
      fits = mid;
    } else {
      not = mid;
    }
  }
  *cut = fits;
}

/* Leaves the COUNT pieces of a line that show in WIDTH, from its start on. Returns how
 * wide they are. */
static int fit_line(TextLayout *layout, size_t count, int width, int rtl) {
  int used = 0;
  for (size_t i = 0; i < count; i++) {
    TextPiece *piece = &layout->pieces[rtl ? count - 1 - i : i];
    const int whole = text_layout_piece_width(layout, piece);
    if (used + whole > width) {
      const int right = piece->x + whole;
      fit_piece(layout, piece, width - used, piece->rtl != rtl);
      piece->width = text_layout_width(layout, piece->start, piece->end);
      piece->x = rtl ? right - piece->width : piece->x;
      width = 0; /* Nothing after it shows. */
    }
    used += text_layout_piece_width(layout, piece);
  }
  return used;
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

/* Paints a TEXT that the scene frees. FILL can color it, and LINED its lines. */
static void paint_run(Bundle *b, int x, int y, char *text, TextFont font,
                      unsigned long color, unsigned lines, const Style *fill,
                      const Style *lined) {
  add_line(b, x, y, font, fill ? style_text_fill(fill, color) : color, text);
  b->scene.text[b->scene.ntext - 1].letter_spacing = font.spacing;
  /* Text decoration draws with the text color unless a color is declared. */
  if (lines & DECORATION_LINES) {
    b->scene.text[b->scene.ntext - 1].decoration = lines;
    b->scene.text[b->scene.ntext - 1].decoration_color =
        lined && (lined->decoration_color_set || lined->decoration_color)
            ? lined->decoration_color
            : color;
  }
}

/* The shadows of a TEXT, below it. A blurred one is many equally faint copies, on a
 * spiral that is as dense as a Gaussian curve of half the blur. */
static void paint_shadows(Bundle *b, int x, int y, const char *text, TextFont font,
                          const CssTextPaint *paint) {
  enum { COPIES = 48, PER_PIXEL = 4, FAINTEST = 3 };

  static const float golden_turn = 2.3999632f;

  for (int i = paint->shadow_count - 1; i >= 0; i--) {
    const float alpha = paint->shadow[i].alpha,
                spread = (float)paint->shadow[i].blur / 2;
    int count = 1 + paint->shadow[i].blur * PER_PIXEL, at[COPIES][3], used = 0;
    const int visible = (int)(alpha / FAINTEST);
    count = count < COPIES ? count : COPIES;
    count = count < visible ? count : visible < 1 ? 1 : visible;
    for (int j = 0; j < count; j++) {
      const float inside = ((float)j + .5f) / (float)count,
                  turn = (float)j * golden_turn;
      const float far = count > 1 ? spread * sqrtf(-2 * logf(1 - inside)) : 0;
      const int dx = paint->shadow[i].x + (int)lroundf(far * cosf(turn));
      const int dy = paint->shadow[i].y + (int)lroundf(far * sinf(turn));
      int same = 0;
      while (same < used && (at[same][0] != dx || at[same][1] != dy)) {
        same++;
      }
      if (same == used) {
        at[used][0] = dx;
        at[used][1] = dy;
        at[used++][2] = 0;
      }
      at[same][2]++;
    }
    for (int j = 0; j < used; j++) {
      const unsigned part = (unsigned)lroundf(alpha * (float)at[j][2] / (float)count);
      if (part) {
        add_line(b, x + at[j][0], y + at[j][1], font,
                 style_background_color(paint->shadow[i].color, part), copy_text(text));
        b->scene.text[b->scene.ntext - 1].letter_spacing = font.spacing;
      }
    }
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
  runs->whole = block_frame(runs, style);
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (child->inline_offset && (child->inline_object || child->text_length)) {
      collect_runs(b, node, runs, 0, font, color,
                   (InlineMeta){.background = STYLE_TRANSPARENT,
                                .owner = -1,
                                .select = run_select(b, (int)(node - b->node), 0),
                                .frame = runs->whole,
                                .lined = style,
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
  dispose_runs(&runs);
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
  dispose_runs(&runs);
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

/* A line whose pieces are painted, from X and Y on. */
typedef struct {
  int x, y;
  LayoutLine box;
  /* Of the text of the block itself. */
  TextFont font;
  unsigned long color;
  unsigned decoration;
  const Style *style;
} PaintedLine;

/* What shows an element inside a line grows with each of its pieces. */
static void cover_owner(Node *owner, int x, int y, int w, int h) {
  if (!owner->h) {
    owner->x = x;
    owner->y = y;
    owner->w = w;
    owner->h = h;
    return;
  }
  const int left = owner->x < x ? owner->x : x;
  const int right = owner->x + owner->w > x + w ? owner->x + owner->w : x + w;
  owner->x = left;
  owner->w = right - left;
  owner->h = y + h - owner->y;
}

/* The background of an inline element behind a piece of its text. */
static void paint_behind(Bundle *b, TextLayout *layout, const InlineRuns *runs,
                         const TextPiece *piece, const PaintedLine *line) {
  const size_t at = text_layout_run(layout, piece->start);
  const InlineMeta *meta = &runs->meta[at];
  const int width = meta->object || meta->background == STYLE_TRANSPARENT
                        ? 0
                        : text_layout_piece_width(layout, piece);
  if (width > 0) {
    const LayoutLine place = line_text(line->box, runs->items[at].font);
    layout_add_rect(b, line->x + piece->x, line->y + place.above, width, place.letters,
                    meta->background, 0, 0, 0);
  }
}

static void paint_piece(Bundle *b, const Node *node, size_t part, TextLayout *layout,
                        const InlineRuns *runs, const TextPiece *piece,
                        const PaintedLine *line) {
  const int x = line->x + piece->x, y = line->y, height = line->box.height;
  const int index = (int)(node - b->node);
  const size_t at = text_layout_run(layout, piece->start);
  const InlineMeta *meta = runs->count ? &runs->meta[at] : NULL;
  Node *owner = meta && meta->owner >= 0 ? &b->node[meta->owner] : NULL;
  const int linked = owner && (owner->event != 0xffff || ui_node_web_link(owner));
  if (meta && meta->object) {
    const int top = y + height - meta->height;
    layout_scene_shift(b, meta->from, meta->to, x, top);
    layout_shift_nodes(b, meta->object - 1, x, top);
    runs->meta[at].placed = 1;
    if (linked) {
      layout_add_button(b, x, top, text_layout_piece_width(layout, piece), meta->height,
                        0, NULL, owner->event, meta->owner, 9, 0, 0, 0, 0, 0, 0, 0);
    }
    return;
  }
  const TextRun *run = meta ? &runs->items[at] : NULL;
  const TextFont font = run ? run->font : line->font;
  const LayoutLine place = line_text(line->box, font);
  const int width = owner ? text_layout_piece_width(layout, piece) : 0;
  size_t lead;
  char *text = text_layout_drawn(layout, piece->start, piece->end, piece->rtl, &lead);
  paint_shadows(b, x, y + place.top, text, font,
                &b->style[(owner ? owner : node)->style_id].text_paint);
  ui_selection_piece(b, index, part, layout, piece, lead, x, y, height, place.top);
  paint_run(b, x, y + place.top, text, font, run ? run->color : line->color,
            run ? run->decoration : line->decoration, run ? NULL : line->style,
            run ? meta->lined : line->style);
  if (!owner || width <= 0) {
    return;
  }
  if (linked) {
    layout_add_button(b, x, y, width, height, 0, NULL, owner->event, meta->owner, 9, 0,
                      0, 0, 0, 0, 0, 0);
  }
  if (label_target(b, meta->owner) >= 0) {
    layout_add_button(b, x, y, width, height, 0, NULL, 0, meta->owner, 7, 0, 0, 0, 0, 0,
                      0, 0);
  }
  cover_owner(owner, x, y, width, height);
}

/* Whether all text of NODE keeps its lines and the box in FONT. */
static int text_fits(Bundle *b, const Node *node, int width, int height, TextFont font,
                     const LayoutBox *box) {
  const Style *style = &b->style[node->style_id];
  InlineRuns runs = {0};
  char *text = flow_text(b, node, 0, node->text_length, font, box->color, &runs);
  for (size_t i = 0; i < runs.count; i++) {
    if (runs.meta[i].object) {
      const int wide =
          layout_preferred_width(b, runs.meta[i].object - 1, width, font.size,
                                 font.font, font.weight, font.italic, 0);
      runs.items[i].box_width = wide > 0 ? wide : -1;
    }
  }
  TextLayout layout;
  text_layout_init_flow(&layout, text, width, layout_break_mode(style, text), font,
                        runs.items, runs.count, box->first_line_advance);
  const size_t most = shown_lines(style);
  int fits = !most || layout.count <= most, used = 0;
  for (size_t i = 0; fits && i < layout.count; i++) {
    const TextLine line = layout.lines[i];
    used += shared_line(style, font, &runs, &layout, line.start, line.end).height;
    fits =
        (height <= 0 || used <= height) &&
        (layout.count > 1 || text_layout_width(&layout, line.start, line.end) <= width);
  }
  text_layout_dispose(&layout);
  dispose_runs(&runs);
  if (text != node->text) {
    free(text);
  }
  return fits;
}

/* The largest size, in half pixels, that suits the text of NODE, as Android's
 * TextLayoutManager looks for it. */
static float fitted_size(Bundle *b, const Node *node, int width, const LayoutBox *box) {
  const Style *style = &b->style[node->style_id];
  const int height =
      box->height > 0 ? box->height - (box->content_y - box->y) - box->padding[2] : 0;
  int least = (int)(node->text_fit * 2), most = (int)(box->size * 2);
  float best = box->size;
  TextFont font = {box->font, box->size, box->weight, box->italic,
                   style->letter_spacing};
  if (least >= most || text_fits(b, node, width, height, font, box)) {
    return best;
  }
  while (least < most) {
    const int middle = (least + most + 1) / 2;
    font.size = middle / 2.0f;
    shrunk = font.size / box->size;
    if (middle < 2 * box->size && text_fits(b, node, width, height, font, box)) {
      least = middle;
    } else {
      most = middle - 1;
    }
  }
  shrunk = 1;
  return least / 2.0f;
}

static int text_range(Bundle *b, Node *node, size_t start, size_t end, int width,
                      const LayoutBox *box);

int layout_node_text_range(Bundle *b, Node *node, size_t start, size_t end, int width,
                           const LayoutBox *box) {
  if (!(node->text_fit > 0) || !node->text || start || end != node->text_length) {
    return text_range(b, node, start, end, width, box);
  }
  LayoutBox small = *box;
  small.size = fitted_size(b, node, width, box);
  shrunk = small.size / box->size;
  const int bottom = text_range(b, node, start, end, width, &small);
  shrunk = 1;
  return bottom;
}

static int text_range(Bundle *b, Node *node, size_t start, size_t end, int width,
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
    dispose_runs(&runs);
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
  text_layout_direct(&layout, css_text_base(style), runs.frames, runs.whole);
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
    const int rtl = text_layout_rtl(&layout, i);
    const int side = text_align_side(style->text_align, rtl);
    int x = box->content_x + (style->text_direction ? 0 : advance_first);
    int line_width = width - advance_first;
    int ellipsis = style->text_overflow == TEXT_OVERFLOW_ELLIPSIS &&
                   style->overflow_x != OVERFLOW_VISIBLE;
    int text_width = (side || rtl || ellipsis || cut)
                         ? text_layout_width(&layout, line.start, words)
                         : 0;
    ellipsis = cut || (ellipsis && text_width > line_width);
    /* Truncation changes paint, not the line box's original font metrics. */
    const LayoutLine shared =
        shared_line(style, font, &runs, &layout, line.start, line.end);
    const int height = shared.height, top = line_text(shared, font).top;
    const int marker_width = ellipsis ? text_font_width(font, "…") : 0;
    size_t count;
    const TextPiece *pieces = text_layout_pieces(&layout, line.start, words,
                                                 ellipsis ? words : line.end, &count);
    /* In a line from right to left the places count from its left end, which is cut. */
    int hidden = 0;
    if (ellipsis) {
      const int shown_width = fit_line(&layout, count, line_width - marker_width, rtl);
      hidden = rtl ? text_width - shown_width - marker_width : 0;
      text_width = shown_width;
    }
    x += app_editor_align_offset(side, rtl, line_width, text_width + marker_width);
    const PaintedLine painted = {x - hidden, y, shared, font, box->color, lines, style};
    if (ellipsis && runs.count) {
      /* Only letters give way to the mark, not what is behind them. */
      pieces = text_layout_pieces(&layout, line.start, words, words, &count);
    }
    for (size_t j = 0; runs.count && j < count; j++) {
      paint_behind(b, &layout, &runs, &pieces[j], &painted);
    }
    if (ellipsis && runs.count) {
      fit_line(&layout, count, line_width - marker_width, rtl);
    }
    for (size_t j = 0; j < count; j++) {
      if (pieces[j].start < pieces[j].end) {
        paint_piece(b, node, part, &layout, &runs, &pieces[j], &painted);
      }
    }
    if (ellipsis) {
      paint_run(b, rtl ? x : x + text_width, y + top, copy_text("…"), font, box->color,
                lines, style, style);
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
  dispose_runs(&runs);
  if (text != node->text) {
    free(text);
  }
  return y;
}

/* What NODE writes with, by its own style and those around it. */
TextFont layout_node_font(const Bundle *b, const Node *node) {
  TextFont font = {0, 16, 0, 0, b->style[node->style_id].letter_spacing};
  unsigned known = 0;
  for (;;) {
    const Style *style = &b->style[node->style_id];
    const unsigned fresh = style->flags & ~known;
    int margin, padding;
    float size;
    layout_elem_defaults(node->tag, &margin, &padding, &size);
    if (fresh & STYLE_SIZE) {
      font.size = style->size;
    } else if (size && !(known & STYLE_SIZE)) {
      font.size = size;
      known |= STYLE_SIZE;
    }
    font.font = (fresh & STYLE_FONT) ? style->font : font.font;
    font.weight = (fresh & STYLE_WEIGHT) ? style->weight : font.weight;
    font.italic = (fresh & STYLE_ITALIC) ? style->italic : font.italic;
    known |= style->flags;
    if (node->parent < 0) {
      return font;
    }
    node = &b->node[node->parent];
  }
}

static int padding_at(const Style *style, int side) {
  const int padding = (style->flags & STYLE_PADDING) && style->padding[side] > 0
                          ? style->padding[side]
                          : 0;
  return padding + css_border_width(style, side);
}

void layout_text_lines(Bundle *b, int index,
                       void (*take)(void *, const LayoutTextLine *), void *context) {
  const Node *node = &b->node[index];
  const Style *style = &b->style[node->style_id];
  const int left = padding_at(style, 3), top = padding_at(style, 0);
  const int width = node->w - left - padding_at(style, 1);
  if (!node->text || !node->text_length || width <= 0) {
    return;
  }
  TextFont font = layout_node_font(b, node);
  const LayoutBox box = {
      .size = font.size,
      .font = font.font,
      .weight = font.weight,
      .italic = font.italic,
      .content_y = top,
      .padding = {0, 0, padding_at(style, 2), 0},
      .height = layout_resolve_height(style, layout_box_edges_y(style, 0, 0))};
  if (node->text_fit > 0) {
    font.size = fitted_size(b, node, width, &box);
    shrunk = font.size / box.size;
  }
  InlineRuns runs = {0};
  char *text = flow_text(b, node, 0, node->text_length, font, 0, &runs);
  shrunk = 1;
  for (size_t i = 0; i < runs.count; i++) {
    if (runs.meta[i].object) {
      const Node *object = &b->node[runs.meta[i].object - 1];
      runs.meta[i].height = object->h;
      runs.items[i].box_width = object->w > 0 ? object->w : -1;
    }
  }
  TextLayout layout;
  text_layout_init_flow(&layout, text, width, layout_break_mode(style, text), font,
                        runs.items, runs.count, 0);
  text_layout_direct(&layout, css_text_base(style), runs.frames, runs.whole);
  int y = top;
  for (size_t i = 0; i < layout.count; i++) {
    const TextLine line = layout.lines[i];
    const int rtl = text_layout_rtl(&layout, i);
    const int wide = text_layout_width(&layout, line.start, line.end);
    const LayoutLine shared =
        shared_line(style, font, &runs, &layout, line.start, line.end);
    TextFont tall = font;
    for (size_t at = runs.count && line.start < line.end
                         ? text_layout_run(&layout, line.start)
                         : runs.count;
         at < runs.count && (!at || runs.items[at - 1].end < line.end); at++) {
      tall = runs.items[at].font.size > tall.size ? runs.items[at].font : tall;
    }
    const PlatformFontMetrics metrics =
        platform_font_metrics(tall.font, tall.size, tall.weight, tall.italic);
    const LayoutTextLine told = {
        .x = left + app_editor_align_offset(text_align_side(style->text_align, rtl),
                                            rtl, width, wide),
        .y = y,
        .width = wide,
        .height = shared.height,
        .ascent = metrics.ascent,
        .descent = metrics.descent,
        .size = tall.size,
        .text = text + line.start,
        .length = line.next - line.start};
    take(context, &told);
    y += shared.height;
  }
  text_layout_dispose(&layout);
  dispose_runs(&runs);
  if (text != node->text) {
    free(text);
  }
}

int layout_node_text(Bundle *b, Node *node, int width, const LayoutBox *box) {
  return layout_node_text_range(b, node, 0, node->text_length, width, box);
}
