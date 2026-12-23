#ifndef ZIRAN_RICH_TEXT_H
#define ZIRAN_RICH_TEXT_H

#include "../bundle_internal.h"
#include "select.h"
#include "text_layout.h"
#include <stdlib.h>
#include <string.h>

/* Styled children partition the control's plain value. Return no runs when
 * they do not match: ordinary text controls keep their existing contract. */
typedef struct {
  TextRun *items;
  size_t count, capacity;
} RichTextRuns;

static inline void rich_text_append(RichTextRuns *runs, size_t end, TextFont font,
                                    unsigned long color, unsigned decoration) {
  if (runs->count == runs->capacity) {
    size_t capacity = runs->capacity ? runs->capacity * 2 : 8;
    TextRun *items = realloc(runs->items, capacity * sizeof *items);
    if (!items) {
      bundle_fatal("cannot allocate rich text runs");
    }
    runs->items = items;
    runs->capacity = capacity;
  }
  runs->items[runs->count++] = (TextRun){end, font, color, decoration, 0, 0};
}

static inline void rich_text_collect(Bundle *b, const Node *node, RichTextRuns *runs,
                                     size_t start, TextFont font, unsigned long color,
                                     unsigned decoration) {
  size_t at = start;
  for (int i = 0; i < node->nkids; i++) {
    const Node *child = &b->node[node->kids[i]];
    if (!child->inline_offset || child->inline_object || !child->text_length) {
      continue;
    }
    size_t offset = start + child->inline_offset - 1;
    if (at < offset) {
      rich_text_append(runs, offset, font, color, decoration);
    }
    const Style *style = &b->style[child->style_id];
    TextFont face = {(style->flags & STYLE_FONT) ? style->font : font.font,
                     (style->flags & STYLE_SIZE) ? style->size : font.size,
                     (style->flags & STYLE_WEIGHT) ? style->weight : font.weight,
                     (style->flags & STYLE_ITALIC) ? style->italic : font.italic,
                     (style->flags & STYLE_LETTER_SPACING) ? style->letter_spacing
                                                           : font.spacing};
    unsigned under = decoration |
                     (select_tag(child, "u") || select_tag(child, "a") ? 1 : 0) |
                     (select_tag(child, "s") || select_tag(child, "del") ? 2 : 0);
    rich_text_collect(b, child, runs, offset, face,
                      (style->flags & STYLE_COLOR) ? style->color : color, under);
    at = offset + child->text_length;
  }
  if (at < start + node->text_length) {
    rich_text_append(runs, start + node->text_length, font, color, decoration);
  }
}

static inline RichTextRuns rich_text_runs(Bundle *b, const Node *node,
                                          const char *value, TextFont font,
                                          unsigned long color) {
  RichTextRuns runs = {0};
  if (node->nkids && node->text && *value && !strcmp(node->text, value)) {
    rich_text_collect(b, node, &runs, 0, font, color, 0);
  }
  return runs;
}
#endif
