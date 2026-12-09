#include "internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static int resolve_slot(Bundle *b, Node *n, int si) {
  int slot;

  if (si >= n->nslots) {
    return 0;
  }
  slot = n->slots[si];
  if (n->slotflags[si] & 2) {
    slot += b->iter < 0 ? 0 : b->iter;
  }
  if ((n->slotflags[si] & 4) && n->slotcode_len[si]) {
    slot += bundle_eval(b, b->whenpool + n->slotcode_off[si], n->slotcode_len[si]);
  }
  if (slot < 0 || slot >= BUNDLE_MAX_STATE) {
    return 0;
  }
  return slot;
}

static void append_text(char **out, size_t *length, size_t *capacity, const char *text,
                        size_t count) {
  if (count > SIZE_MAX - *length - 1) {
    bundle_fatal("formatted text too long");
  }
  size_t needed = *length + count + 1;
  if (needed > *capacity) {
    size_t next = *capacity <= SIZE_MAX / 2 ? *capacity * 2 : needed;
    if (next < needed) {
      next = needed;
    }
    char *grown = realloc(*out, next);
    if (!grown) {
      bundle_fatal("cannot allocate formatted text");
    }
    *out = grown;
    *capacity = next;
  }
  memcpy(*out + *length, text, count);
  *length += count;
}

char *layout_format_node(Bundle *b, Node *n) {
  const char *f = n->text ? n->text : "";
  size_t length = 0, capacity = strlen(f) + 1;
  char *out = malloc(capacity);
  int si = 0;
  if (!out) {
    bundle_fatal("cannot allocate formatted text");
  }
  while (*f) {
    size_t literal = strcspn(f, "%");
    if (literal) {
      append_text(&out, &length, &capacity, f, literal);
      f += literal;
    } else if ((f[1] == 'd' || f[1] == 's') && si < n->nslots) {
      int slot = resolve_slot(b, n, si++);
      char number[32];
      const char *value;
      if (f[1] == 's') {
        value = b->state_text[slot] ? b->state_text[slot] : "";
      } else {
        snprintf(number, sizeof number, "%d", b->state[slot]);
        value = number;
      }
      append_text(&out, &length, &capacity, value, strlen(value));
      f += 2;
    } else {
      append_text(&out, &length, &capacity, "%", 1);
      f += f[1] == '%' ? 2 : 1;
    }
  }
  out[length] = 0;
  return out;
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
  runs->items[runs->count++] = (TextRun){end, font, color};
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
                      size_t length, TextFont font, unsigned long color) {
  int inset =
      (height - platform_text_height(font.font, font.size, font.weight, font.italic)) /
      2;
  layout_append_line(b, x, y + inset, font.size, font.font, font.weight, font.italic,
                     color, text, (int)length);
  b->scene.text[b->scene.ntext - 1].letter_spacing = font.spacing;
}

int layout_node_text(Bundle *b, Node *node, int width, const LayoutBox *box) {
  char *text = layout_format_node(b, node);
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
  if (runs.count) {
    text_layout_init_runs(&layout, text, width, multiline, font, runs.items,
                          runs.count);
  } else {
    text_layout_init(&layout, text, width, multiline, font);
  }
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
                box->color);
    } else if (line.start < line.end) {
      size_t first = text_layout_run(&layout, line.start);
      size_t last = text_layout_run(&layout, line.end - 1);
      size_t start = line.start;
      for (size_t j = first; j <= last; j++) {
        const TextRun *run = &runs.items[j];
        size_t end = run->end < line.end ? run->end : line.end;
        paint_run(b, x, y, height, text + start, end - start, run->font, run->color);
        if (j < last) {
          x += text_layout_width(&layout, start, end);
        }
        start = end;
      }
    }
    if (ellipsis) {
      paint_run(b, marker_x, y, height, "…", strlen("…"), font, box->color);
    }
    y += height;
  }
  text_layout_dispose(&layout);
  free(runs.items);
  free(text);
  return y;
}
