#include "../../../src/ui/layout/internal.h"
#include "../../../src/ui/tree.h"
#include "../../../src/ui/css/css.h"
#include "../../../src/ui/css/font.h"
#include "../../../src/ui/layout/list.h"
#include <assert.h>
#include <stdlib.h>

/* Deterministic host metrics make marker placement observable independently
 * of platform font rasterization; window pixels are checked by the Markdown
 * same-image native/browser consumer. */
static char painted[64];
static int painted_x, painted_y;

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  (void)spacing;
  return (int)strlen(text) * 8;
}

int platform_text_height(int font, float size, int weight, int italic) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  return 16;
}

LayoutLine layout_line(TextFont font, int height) {
  const int letters =
      platform_text_height(font.font, font.size, font.weight, font.italic);
  return (LayoutLine){height, (height - letters) / 2, letters, (height - letters) / 2,
                      -1};
}

int layout_line_height(const Style *style, float size, int font, int weight,
                       int italic) {
  (void)style;
  return platform_text_height(font, size, weight, italic) + 4;
}

void layout_append_line(Bundle *b, int x, int y, float size, int font, int weight,
                        int italic, unsigned long color, const char *text, int length) {
  (void)b;
  (void)size;
  (void)font;
  (void)weight;
  (void)italic;
  (void)color;
  assert(length < (int)sizeof painted);
  memcpy(painted, text, (size_t)length);
  painted[length] = 0;
  painted_x = x;
  painted_y = y;
}

void css_font_family(Style *style, const char *value) {
  (void)style;
  (void)value;
  abort(); /* No font-family declarations in this fixture. */
}

static void marker(int type, long long number, const char *expected) {
  char actual[64];
  list_marker_text(actual, sizeof actual, type, number);
  assert(!strcmp(actual, expected));
}

int main(void) {
  marker(LIST_DECIMAL, 3, "3.");
  marker(LIST_DECIMAL, -2, "-2.");
  marker(LIST_DECIMAL_LEADING_ZERO, -3, "-03.");
  marker(LIST_DECIMAL_LEADING_ZERO, 0, "00.");
  marker(LIST_LOWER_ALPHA, 26, "z.");
  marker(LIST_LOWER_ALPHA, 27, "aa.");
  marker(LIST_UPPER_ALPHA, 703, "AAA.");
  marker(LIST_LOWER_ROMAN, 49, "xlix.");
  marker(LIST_UPPER_ROMAN, 3999, "MMMCMXCIX.");
  marker(LIST_UPPER_ROMAN, 4000, "4000.");
  marker(LIST_LOWER_ALPHA, 0, "0.");
  marker(LIST_DISC, 1, "\xe2\x80\xa2");
  marker(LIST_CIRCLE, 1, "\xe2\x97\xa6");
  marker(LIST_SQUARE, 1, "\xe2\x96\xaa");

  Bundle *b = calloc(1, sizeof *b);
  assert(b);
  b->node[0].tag = UI_TAG_ol;
  b->node[0].parent = -1;
  static uint16_t kids[3];
  b->node[0].kids = kids;
  b->node[0].nkids = 3;
  for (int i = 1; i <= 3; i++) {
    b->node[0].kids[i - 1] = i;
    b->node[i].tag = UI_TAG_li;
    b->node[i].parent = 0;
    b->node[i].style_id = i;
    b->style[i].list_type = LIST_DECIMAL;
  }
  assert(layout_list_ordinal(b, 3) == 3);
  b->node[0].list_start_set = 1;
  b->node[0].list_start = 3;
  assert(layout_list_ordinal(b, 1) == 3);
  assert(layout_list_ordinal(b, 3) == 5);
  b->node[2].list_value_set = 1;
  b->node[2].list_value = -1;
  assert(layout_list_ordinal(b, 3) == 0);
  b->node[0].list_reversed = 1;
  assert(layout_list_ordinal(b, 1) == 3);
  assert(layout_list_ordinal(b, 3) == -2);
  b->node[0].list_start_set = 0;
  b->node[2].list_value_set = 0;
  assert(layout_list_ordinal(b, 1) == 3);
  assert(layout_list_ordinal(b, 3) == 1);
  b->node[2].tag = UI_TAG_div;
  assert(layout_list_ordinal(b, 1) == 2);
  assert(layout_list_ordinal(b, 3) == 1);
  assert(layout_list_ordinal(b, 2) == 0);

  LayoutBox box = {.content_x = 50, .content_y = 20, .size = 18};
  assert(layout_list_marker(b, 1, 100, &box) == 0);
  assert(!strcmp(painted, "2.") && painted_x == 26 && painted_y == 22);
  b->style[1].text_direction = 1;
  assert(layout_list_marker(b, 1, 100, &box) == 0);
  assert(!strcmp(painted, ".2") && painted_x == 158);
  b->style[1].text_direction = 0;
  b->style[1].list_position = LIST_INSIDE;
  assert(layout_list_marker(b, 1, 100, &box) == 24);
  assert(painted_x == 50);
  b->style[1].list_type = LIST_NONE;
  painted[0] = 0;
  assert(layout_list_marker(b, 1, 100, &box) == 0 && !painted[0]);
  free(b);

  Style outer_style, inner_style, item_style;
  CssNode outer = {.tag = "ol"};
  css_compute(&outer, &outer_style);
  assert(outer_style.list_type == LIST_DECIMAL);
  outer.computed = &outer_style;
  CssNode item = {.tag = "li", .parent = &outer};
  css_compute(&item, &item_style);
  assert(item_style.list_type == LIST_DECIMAL);
  CssNode inner = {.tag = "ul", .parent = &outer};
  css_compute(&inner, &inner_style);
  assert(inner_style.list_type == LIST_CIRCLE);
  inner.computed = &inner_style;
  CssNode third = {.tag = "ul", .parent = &inner};
  css_compute(&third, &item_style);
  assert(item_style.list_type == LIST_SQUARE);
  inner.inline_style = "list-style: upper-roman inside";
  css_compute(&inner, &inner_style);
  assert(inner_style.list_type == LIST_UPPER_ROMAN &&
         inner_style.list_position == LIST_INSIDE);
  item.parent = &inner;
  item.inline_style =
      "display:list-item;list-style-type:inherit;list-style-position:initial";
  css_compute(&item, &item_style);
  assert(item_style.list_type == LIST_UPPER_ROMAN &&
         item_style.list_position == LIST_OUTSIDE);
  assert(item_style.display == STYLE_DISPLAY_LIST_ITEM);
  item.inline_style =
      "list-style-type:none;list-style-type:unrecognized;list-style-position:unset";
  css_compute(&item, &item_style);
  assert(item_style.list_type == LIST_NONE && item_style.list_position == LIST_INSIDE);
  css_reset();
  puts("PASS shared list counters, marker placement, CSS defaults and inheritance");
}
