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

int layout_wrap_text(Bundle *b, int x, int y, int width, int size, int font, int weight,
                     int italic, unsigned long color, const char *para,
                     const Style *style) {
  TextFont f = {font, size, weight, italic, style->letter_spacing};
  TextLayout layout;
  text_layout_init(&layout, para, width, 1, f);
  int height = layout_line_height(style, size, font, weight, italic);
  int inset = (height - platform_text_height(font, size, weight, italic)) / 2;
  for (size_t i = 0; i < layout.count; i++) {
    TextLine line = layout.lines[i];
    int dx = 0;
    if (style->text_align) {
      int spare = width - text_layout_width(&layout, line.start, line.end);
      dx = style->text_align == 1 ? spare / 2 : spare;
    }
    layout_append_line(b, x + dx, y + inset, size, font, weight, italic, color,
                       para + line.start, (int)(line.end - line.start));
    b->scene.text[b->scene.ntext - 1].letter_spacing = f.spacing;
    y += height;
  }
  text_layout_dispose(&layout);
  return y;
}
