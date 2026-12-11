#include "internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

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
  size_t count, capacity;
} InlineRuns;

static void append_run(InlineRuns *runs, size_t end, TextFont font,
                       unsigned long color) {
  if (runs->count) {
    TextRun *previous = &runs->items[runs->count - 1];
    TextFont f = previous->font;
    if (f.font == font.font && f.size == font.size && f.weight == font.weight &&
        f.italic == font.italic && f.spacing == font.spacing &&
        previous->color == color) {
      previous->end = end;
      return;
    }
  }
  if (runs->count == runs->capacity) {
    size_t capacity = runs->capacity ? runs->capacity * 2 : 8;
    TextRun *items = realloc(runs->items, capacity * sizeof *items);
    if (!items) {
      bundle_fatal("cannot allocate inline text runs");
    }
    runs->items = items;
    runs->capacity = capacity;
  }
  runs->items[runs->count++] = (TextRun){end, font, color, 0};
}

static void collect_runs(Bundle *b, const Node *node, InlineRuns *runs, size_t start,
                         TextFont font, unsigned long color) {
  size_t at = start;
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (!child->inline_offset || !child->text_length) {
      continue;
    }
    size_t offset = start + child->inline_offset - 1;
    if (at < offset) {
      append_run(runs, offset, font, color);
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
                 (style->flags & STYLE_COLOR) ? style->color : color);
    at = offset + child->text_length;
  }
  if (at < start + node->text_length) {
    append_run(runs, start + node->text_length, font, color);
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

int layout_node_text(Bundle *b, Node *node, int width, const LayoutBox *box) {
  char *text = layout_copy_text(node);
  int y = box->content_y;
  if (!*text) {
    free(text);
    return y;
  }
  const Style *style = &b->style[node->style_id];
  TextFont font = {box->font, box->size, box->weight, box->italic,
                   style->letter_spacing};
  InlineRuns runs = {0};
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (child->inline_offset && child->text_length) {
      collect_runs(b, node, &runs, 0, font, box->color);
      break;
    }
  }
  int multiline = style->white_space != WHITE_SPACE_NOWRAP;
  if (!multiline) {
    collapse_spaces(text, &runs);
  }
  TextLayout layout;
  text_layout_init_cached(&layout, text, width, multiline, font, runs.items,
                          runs.count);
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
        paint_run(b, x, y, height, text + start, end - start, run->font, run->color,
                  NULL);
        if (j < last) {
          x += text_layout_width(&layout, start, end);
        }
        start = end;
      }
    }
    if (ellipsis) {
      paint_run(b, marker_x, y, height, "…", strlen("…"), font, box->color, style);
    }
    y += height;
  }
  text_layout_dispose(&layout);
  free(runs.items);
  free(text);
  return y;
}
