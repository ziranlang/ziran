/* Generic HTML/CSS list markers. Included by box.c to share the layout core
 * across every native host without a platform-specific painter. */
#include <limits.h>
#include <stdio.h>
#include <string.h>

static int list_item(const Bundle *b, const Node *n) {
  const Style *s = &b->style[n->style_id];
  return (s->flags & STYLE_DISPLAY) ? s->display == STYLE_DISPLAY_LIST_ITEM
                                    : n->tag == UI_TAG_li || n->opener;
}

long long layout_list_ordinal(const Bundle *b, int index) {
  const Node *n = &b->node[index];
  if (!list_item(b, n)) {
    return 0;
  }
  if (n->parent < 0) {
    return n->list_value_set ? n->list_value : 1;
  }
  const Node *parent = &b->node[n->parent];
  int step = parent->tag == UI_TAG_ol && parent->list_reversed ? -1 : 1;
  long long ordinal = 1;
  if (parent->tag == UI_TAG_ol && parent->list_start_set) {
    ordinal = parent->list_start;
  } else if (step < 0) {
    ordinal = 0;
    for (int i = 0; i < parent->nkids; i++) {
      if (list_item(b, &b->node[parent->kids[i]])) {
        ordinal++;
      }
    }
  }
  for (int i = 0; i < parent->nkids; i++) {
    int child = parent->kids[i];
    const Node *item = &b->node[child];
    if (!list_item(b, item)) {
      continue;
    }
    if (item->list_value_set) {
      ordinal = item->list_value;
    }
    if (child == index) {
      return ordinal;
    }
    ordinal += step;
  }
  return ordinal;
}

static void list_marker_text(char *text, size_t capacity, int type, long long value) {
  if (type == LIST_DISC || type == LIST_CIRCLE || type == LIST_SQUARE) {
    snprintf(text, capacity, "%s",
             type == LIST_DISC     ? "\xe2\x80\xa2"
             : type == LIST_CIRCLE ? "\xe2\x97\xa6"
                                   : "\xe2\x96\xaa");
    return;
  }
  if ((type == LIST_LOWER_ALPHA || type == LIST_UPPER_ALPHA) && value > 0) {
    char reverse[32];
    int count = 0;
    while (value && count < (int)sizeof reverse) {
      value--;
      reverse[count++] = (char)((type == LIST_LOWER_ALPHA ? 'a' : 'A') + value % 26);
      value /= 26;
    }
    int at = 0;
    while (count && (size_t)at + 2 < capacity) {
      text[at++] = reverse[--count];
    }
    text[at++] = '.';
    text[at] = 0;
    return;
  }
  /* CSS predefined Roman styles use decimal outside their 1..3999 range. */
  if ((type == LIST_LOWER_ROMAN || type == LIST_UPPER_ROMAN) && value > 0 &&
      value < 4000) {
    static const struct {
      int value;
      const char *text;
    } roman[] = {{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"},
                 {90, "XC"},  {50, "L"},   {40, "XL"}, {10, "X"},   {9, "IX"},
                 {5, "V"},    {4, "IV"},   {1, "I"}};

    size_t at = 0;
    for (size_t i = 0; i < sizeof roman / sizeof *roman; i++) {
      while (value >= roman[i].value) {
        for (const char *p = roman[i].text; *p && at + 2 < capacity; p++) {
          text[at++] = type == LIST_LOWER_ROMAN ? (char)(*p + 'a' - 'A') : *p;
        }
        value -= roman[i].value;
      }
    }
    text[at++] = '.';
    text[at] = 0;
    return;
  }
  if (type == LIST_DECIMAL_LEADING_ZERO && value > -10 && value < 10) {
    snprintf(text, capacity, "%s0%lld.", value < 0 ? "-" : "",
             value < 0 ? -value : value);
  } else {
    snprintf(text, capacity, "%lld.", value);
  }
}

/* Where a mark of WIDTH begins that takes ADVANCE before the text, in or beside a
 * content box of ROOM. */
static int mark_left(const Style *s, const LayoutBox *box, int room, int width,
                     int advance) {
  const int inside = s->list_position == LIST_INSIDE;
  return box->content_x + (s->text_direction ? room - width + (inside ? 0 : advance)
                           : inside          ? 0
                                             : -advance);
}

/* The triangle of a font is small: take it from a larger size, on the same baseline. */
static int disclosure_marker(Bundle *b, const Node *n, const Style *s, int room,
                             const LayoutBox *box) {
  const int open = s->list_type == LIST_DISCLOSURE_OPEN ||
                   (n->opener && b->node[n->parent].details == DETAILS_OPEN);
  const char *text = open                ? "\xe2\x96\xbe"
                     : s->text_direction ? "\xe2\x97\x82"
                                         : "\xe2\x96\xb8";
  const float size = box->size * 1.6f;
  const int advance = (int)(box->size * 1.06f + 0.5f);
  const TextFont font = {box->font, box->size, 40, 0, 0};
  const int larger = platform_text_height(box->font, size, 40, 0) -
                     platform_text_height(box->font, box->size, 40, 0);
  const int width = platform_text_width(box->font, size, 40, 0, 0, text);
  const int line =
      layout_line_height(s, box->size, box->font, box->weight, box->italic);
  const int left = mark_left(s, box, room, 0, advance);
  const int middle = (int)(box->size * 0.37f);
  layout_append_line(b, left + (s->text_direction ? -middle : middle) - width / 2,
                     box->content_y + layout_line(font, line).top - larger * 7 / 10,
                     size, box->font, 40, 0, box->color, text, 3);
  return s->list_position == LIST_INSIDE ? advance : 0;
}

int layout_list_marked(const Bundle *b, int index) {
  const Node *n = &b->node[index];
  return list_item(b, n) && b->style[n->style_id].list_type != LIST_NONE;
}

int layout_list_marker(Bundle *b, int index, int room, const LayoutBox *box) {
  const Node *n = &b->node[index];
  const Style *s = &b->style[n->style_id];
  if (!layout_list_marked(b, index)) {
    return 0;
  }
  if (s->list_type == LIST_DISCLOSURE_CLOSED || s->list_type == LIST_DISCLOSURE_OPEN) {
    return disclosure_marker(b, n, s, room, box);
  }
  char text[64];
  list_marker_text(text, sizeof text, s->list_type, layout_list_ordinal(b, index));
  const size_t length = strlen(text);
  if (s->text_direction && length > 1 && text[length - 1] == '.') {
    /* The point follows the number on its left. */
    memmove(text + 1, text, length - 1);
    text[0] = '.';
  }
  int width =
      platform_text_width(box->font, box->size, box->weight, box->italic, 0, text);
  int gap = platform_text_width(box->font, box->size, box->weight, box->italic, 0, " ");
  int inside = s->list_position == LIST_INSIDE;
  int x = mark_left(s, box, room, width, gap + width);
  const TextFont font = {box->font, box->size, box->weight, box->italic, 0};
  int line = layout_line_height(s, box->size, box->font, box->weight, box->italic);
  layout_append_line(b, x, box->content_y + layout_line(font, line).top, box->size,
                     box->font, box->weight, box->italic, box->color, text,
                     (int)strlen(text));
  return inside ? width + gap : 0;
}
