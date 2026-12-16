#include "internal.h"
#include <stdint.h>
#include "../../zx/unicode_upper.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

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
  size_t low = 0, high = sizeof unicode_upper / sizeof *unicode_upper;
  while (low < high) {
    size_t mid = low + (high - low) / 2;
    if (unicode_upper[mid].point < point) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  int used = 0;
  if (low < sizeof unicode_upper / sizeof *unicode_upper &&
      unicode_upper[low].point == point) {
    const unsigned char count = unicode_upper[low].length;
    for (int i = 0; i < count; i++) {
      uint32_t unit = unicode_upper[low].units[i];
      if (unit >= 0xd800 && unit <= 0xdbff && i + 1 < count) {
        uint32_t next = unicode_upper[low].units[i + 1];
        unit = 0x10000 + ((unit - 0xd800) << 10) + next - 0xdc00;
        i++;
      }
      used += encode_utf8(out + used, unit);
    }
    return used;
  }
  return encode_utf8(out, point);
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

char *layout_copy_text(const Node *node) {
  char *text = strdup(node->text ? node->text : "");
  if (!text) {
    bundle_fatal("cannot allocate layout text");
  }
  return text;
}

void layout_append_line(Bundle *b, int x, int y, int size, int font, int weight,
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

int layout_line_height(const Style *s, int size, int font, int weight, int italic) {
  if ((s->flags & STYLE_LINE_HEIGHT) && s->line_height >= 0) {
    return (int)lroundf(s->line_height * (s->line_height_relative ? size : 1));
  }
  return platform_text_height(font, size, weight, italic) + 2;
}

typedef struct {
  TextRun *items;
  unsigned long *backgrounds;
  size_t count, capacity;
} InlineRuns;

static void append_run(InlineRuns *runs, size_t end, TextFont font, unsigned long color,
                       unsigned long background) {
  if (runs->count) {
    TextRun *previous = &runs->items[runs->count - 1];
    TextFont f = previous->font;
    if (f.font == font.font && f.size == font.size && f.weight == font.weight &&
        f.italic == font.italic && f.spacing == font.spacing &&
        previous->color == color && runs->backgrounds[runs->count - 1] == background) {
      previous->end = end;
      return;
    }
  }
  if (runs->count == runs->capacity) {
    size_t capacity = runs->capacity ? runs->capacity * 2 : 8;
    TextRun *items = realloc(runs->items, capacity * sizeof *items);
    runs->backgrounds =
        realloc(runs->backgrounds, capacity * sizeof *runs->backgrounds);
    if (!items || !runs->backgrounds) {
      bundle_fatal("cannot allocate inline text runs");
    }
    runs->items = items;
    runs->capacity = capacity;
  }
  runs->backgrounds[runs->count] = background;
  runs->items[runs->count++] = (TextRun){end, font, color, 0};
}

static void collect_runs(Bundle *b, const Node *node, InlineRuns *runs, size_t start,
                         TextFont font, unsigned long color, unsigned long background) {
  size_t at = start;
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (!child->inline_offset || !child->text_length) {
      continue;
    }
    size_t offset = start + child->inline_offset - 1;
    if (at < offset) {
      append_run(runs, offset, font, color, background);
    }
    const Style *style = &b->style[child->style_id];
    TextFont child_font = {
        (style->flags & STYLE_FONT) ? style->font : font.font,
        (style->flags & STYLE_SIZE) ? style->size : font.size,
        (style->flags & STYLE_WEIGHT) ? style->weight : font.weight,
        (style->flags & STYLE_ITALIC) ? style->italic : font.italic,
        (style->flags & STYLE_LETTER_SPACING) ? style->letter_spacing : font.spacing,
    };
    collect_runs(b, child, runs, offset, child_font,
                 (style->flags & STYLE_COLOR) ? style->color : color,
                 (style->flags & STYLE_BG) && style->bg != STYLE_TRANSPARENT
                     ? style->bg
                     : background);
    at = offset + child->text_length;
  }
  if (at < start + node->text_length) {
    append_run(runs, start + node->text_length, font, color, background);
  }
}

static int line_height(const Style *style, TextFont font) {
  return layout_line_height(style, font.size, font.font, font.weight, font.italic);
}

/* Collapsing in place keeps inline run boundaries in the same coordinate space
 * as the rendered text. The node's original value remains intact. */
static void collapse_spaces(char *text, InlineRuns *runs) {
  size_t written = 0, run = 0;
  for (size_t at = 0; text[at]; at++) {
    char c = text[at];
    int space = c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
    if (!space || (written && text[written - 1] != ' ')) {
      text[written++] = space ? ' ' : c;
    }
    while (run < runs->count && runs->items[run].end == at + 1) {
      runs->items[run++].end = written;
    }
  }
  if (written && text[written - 1] == ' ') {
    written--;
  }
  text[written] = 0;
  for (size_t i = 0; i < runs->count; i++) {
    if (runs->items[i].end > written) {
      runs->items[i].end = written;
    }
  }
}

int layout_text_width(const Node *node, const Style *style, TextFont font) {
  const char *source = node->text ? node->text : "";
  if (!style->html) {
    return text_font_width(font, source);
  }
  char *text = style->text_transform ? transform_text(source, style->text_transform)
                                     : layout_copy_text(node);
  if (style->white_space == WHITE_SPACE_NORMAL ||
      style->white_space == WHITE_SPACE_NOWRAP) {
    collapse_spaces(text, &(InlineRuns){0});
  }
  int width = text_font_width(font, text);
  free(text);
  return width;
}

/* Pre-line keeps hard breaks while collapsing other whitespace runs. */
static void collapse_spaces_keep_breaks(char *text, InlineRuns *runs) {
  size_t written = 0, run = 0;
  int pending_break = 0;
  for (size_t at = 0; text[at]; at++) {
    char c = text[at];
    int space = c == ' ' || c == '\t' || c == '\r' || c == '\f';
    int brk = c == '\n';
    if (brk) {
      pending_break = 1;
      continue;
    }
    if (space) {
      if (!written || text[written - 1] == ' ' || text[written - 1] == '\n') {
        goto sync;
      }
      text[written++] = ' ';
      goto sync;
    }
    if (pending_break) {
      if (written) {
        text[written++] = '\n';
      }
      pending_break = 0;
    }
    text[written++] = c;
  sync:
    while (run < runs->count && runs->items[run].end == at + 1) {
      runs->items[run++].end = written;
    }
  }
  text[written] = 0;
  for (size_t i = 0; i < runs->count; i++) {
    if (runs->items[i].end > written) {
      runs->items[i].end = written;
    }
  }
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

static void paint_run(Bundle *b, int x, int y, int height, const char *text,
                      size_t length, TextFont font, unsigned long color,
                      const Style *style) {
  int inset =
      (height - platform_text_height(font.font, font.size, font.weight, font.italic)) /
      2;
  layout_append_line(b, x, y + inset, font.size, font.font, font.weight, font.italic,
                     color, text, (int)length);
  b->scene.text[b->scene.ntext - 1].letter_spacing = font.spacing;
  /* Text decoration draws with the text color unless a color is declared. */
  if (style && style->decoration_set && style->decoration) {
    b->scene.text[b->scene.ntext - 1].decoration = style->decoration;
    b->scene.text[b->scene.ntext - 1].decoration_color =
        (style->decoration_color_set || style->decoration_color)
            ? style->decoration_color
            : color;
  }
}

int layout_node_text_range(Bundle *b, Node *node, size_t start, size_t end, int width,
                           const LayoutBox *box) {
  int y = box->content_y;
  if (!node->text || start == end) {
    return y;
  }
  if (start > end || end > node->text_length) {
    bundle_fatal("invalid flow text range");
  }
  const Style *style = &b->style[node->style_id];
  TextFont font = {box->font, box->size, box->weight, box->italic,
                   style->letter_spacing};
  /* Ordinary paragraphs can borrow node text until paint_run copies the lines. */
  int normal = style->white_space == WHITE_SPACE_NORMAL;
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
  } else if (normal || style->white_space == WHITE_SPACE_PRE_LINE ||
             style->white_space == WHITE_SPACE_NOWRAP) {
    text = strdup(source);
    if (!text) {
      bundle_fatal("cannot allocate layout text");
    }
  }
  if (source != node->text && text != source) {
    free(source);
  }
  InlineRuns runs = {0};
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (child->inline_offset && child->text_length) {
      collect_runs(b, node, &runs, 0, font, box->color, STYLE_TRANSPARENT);
      break;
    }
  }
  /* Inline runs use offsets in the full parent text. Clip them to this
   * anonymous line box without changing the retained element tree. */
  size_t used = 0, previous = 0;
  for (size_t i = 0; i < runs.count; i++) {
    size_t next = runs.items[i].end;
    if (next > start && previous < end) {
      runs.items[used] = runs.items[i];
      runs.items[used].end = (next < end ? next : end) - start;
      runs.backgrounds[used++] = runs.backgrounds[i];
    }
    previous = next;
  }
  runs.count = used;
  TextBreakMode mode = TEXT_WRAP;
  if (style->white_space == WHITE_SPACE_PRE) {
    mode = TEXT_HARD_BREAKS;
  } else if (style->white_space == WHITE_SPACE_NOWRAP) {
    mode = TEXT_SINGLE_LINE;
  }
  if (style->white_space == WHITE_SPACE_PRE_LINE) {
    /* Pre-line collapses space runs but keeps hard line breaks. */
    collapse_spaces_keep_breaks(text, &runs);
  } else if (normal || mode == TEXT_SINGLE_LINE) {
    collapse_spaces(text, &runs);
    if (!*text) {
      free(runs.backgrounds);
      free(runs.items);
      free(text);
      return y;
    }
  }
  TextLayout layout;
  text_layout_init_cached(&layout, text, width, mode, font, runs.items, runs.count);
  int base_height = line_height(style, font);
  for (size_t i = 0; i < layout.count; i++) {
    TextLine line = layout.lines[i];
    int x = box->content_x, height = base_height;
    int ellipsis = style->text_overflow == TEXT_OVERFLOW_ELLIPSIS &&
                   style->overflow_x != OVERFLOW_VISIBLE;
    int text_width = (style->text_align || ellipsis)
                         ? text_layout_width(&layout, line.start, line.end)
                         : 0;
    ellipsis = ellipsis && text_width > width;
    /* Truncation changes paint, not the line box's original font metrics. */
    if (runs.count && line.start < line.end) {
      size_t first = text_layout_run(&layout, line.start);
      size_t last = text_layout_run(&layout, line.end - 1);
      for (size_t j = first; j <= last; j++) {
        int next_height = line_height(style, runs.items[j].font);
        if (next_height > height) {
          height = next_height;
        }
      }
    }
    int marker_width = ellipsis ? text_font_width(font, "…") : 0;
    if (ellipsis) {
      line.end = fitting_end(&layout, line, width - marker_width);
      text_width = text_layout_width(&layout, line.start, line.end);
    }
    if (style->text_align) {
      int spare = width - text_width - marker_width;
      if (ellipsis && spare < 0) {
        spare = 0;
      }
      x += style->text_align == 1 ? spare / 2 : spare;
    }
    int marker_x = x + text_width;
    if (!runs.count) {
      paint_run(b, x, y, height, text + line.start, line.end - line.start, font,
                box->color, style);
    } else if (line.start < line.end) {
      size_t first = text_layout_run(&layout, line.start);
      size_t last = text_layout_run(&layout, line.end - 1);
      size_t start = line.start;
      for (size_t j = first; j <= last; j++) {
        const TextRun *run = &runs.items[j];
        size_t end = run->end < line.end ? run->end : line.end;
        unsigned long background = runs.backgrounds[j];
        int advance = j < last || background != STYLE_TRANSPARENT
                          ? text_layout_width(&layout, start, end)
                          : 0;
        if (advance > 0 && background != STYLE_TRANSPARENT) {
          layout_add_rect(b, x, y, advance, height, background, 0, 0, 0);
        }
        paint_run(b, x, y, height, text + start, end - start, run->font, run->color,
                  NULL);
        x += advance;
        start = end;
      }
    }
    if (ellipsis) {
      paint_run(b, marker_x, y, height, "…", strlen("…"), font, box->color, style);
    }
    y += height;
  }
  text_layout_dispose(&layout);
  free(runs.backgrounds);
  free(runs.items);
  if (text != node->text) {
    free(text);
  }
  return y;
}

int layout_node_text(Bundle *b, Node *node, int width, const LayoutBox *box) {
  return layout_node_text_range(b, node, 0, node->text_length, width, box);
}
