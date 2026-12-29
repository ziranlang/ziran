/* Use the field painter directly, without a platform editor or a display. */
#include "ui/layout/controls.c"
#include "ui/css/internal.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

static Bundle bundle;

void bundle_fatal(const char *fmt, ...) {
  fputs(fmt, stderr);
  abort();
}

void css_font_family(Style *style, const char *value) {
  (void)style;
  (void)value;
  abort();
}

/* Fixed metrics for the ASCII fixtures, one 8px cell per letter. */
int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  (void)spacing;
  return 8 * (int)strlen(text);
}

int platform_text_height(int font, float size, int weight, int italic) {
  (void)font;
  (void)weight;
  (void)italic;
  return (int)size;
}

PlatformFontMetrics platform_font_metrics(int font, float size, int weight,
                                          int italic) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  abort();
}

static void wrapping(const char *css, int minimum, int count) {
  Bundle *b = &bundle;
  Node node = {.text = "abcdefghij"};
  Style style = {0};
  css_apply_inline(css, &style);
  TextFont font = {.size = 16};
  assert(layout_text_minimum(&node, &style, font) == minimum);
  TextLayout lines;
  text_layout_init_cached(&lines, node.text, 32, layout_break_mode(&style, node.text),
                          font, NULL, 0);
  text_layout_direct(&lines, BIDI_LTR, NULL, 0);
  for (size_t i = 0; i < lines.count; i++) {
    layout_paint_row(b, &lines, i, 0, (int)i * 16, 0x123456);
  }
  assert(b->scene.ntext == count);
  for (int i = 0; i < count; i++) {
    const AppText *row = &b->scene.text[i];
    const char *want[] = {"abcd", "efgh", "ij"};
    assert(row->y == i * 16 && !strcmp(row->text, count == 1 ? node.text : want[i]));
  }
  text_layout_dispose(&lines);
  layout_scene_restore(b, (LayoutMark){0});
}

/* Frame overrides can change the style without changing the origin address. */
static void changed_origin(void) {
  css_reset();
  css_cache_tree(1);
  CssNode node = {.tag = "input", .inline_style = "color:#123456"};
  Style base, hint;
  css_compute(&node, &base);
  node.computed = &base;
  node.pseudo_element = "placeholder";
  css_compute(&node, &hint);
  assert(hint.color == 0x123456);
  base.color = 0xabcdef;
  css_compute(&node, &hint);
  assert(hint.color == 0xabcdef);
  base.color = 0x123456;
  css_compute(&node, &hint);
  assert(hint.color == 0x123456);
  css_cache_tree(0);
}

/* Exercise zero, dense and isolated bytes independently of property parsing. */
static void cache_roundtrip(void) {
  css_reset();
  CssNode node = {.tag = "input"};
  char value[32];
  node.inline_style = value;
  for (size_t i = 0; i < sizeof(Style) + 2; i++) {
    Style input, output;
    memset(&input, i == sizeof input ? 0xff : 0, sizeof input);
    if (i < sizeof input) {
      ((unsigned char *)&input)[i] = 0xa5;
    }
    snprintf(value, sizeof value, "width:%zupx", i);
    assert(!css_cache_get(&node, &output));
    css_cache_put(&input);
    memset(&output, 0x55, sizeof output);
    assert(css_cache_get(&node, &output));
    assert(!memcmp(&input, &output, sizeof input));
  }
  css_reset();
}

static void field_fill(void) {
  Bundle *b = &bundle;
  Node *n = &b->node[0];
  n->tag = UI_TAG_input;
  css_reset();
  css_add_text("input{color:#123456;-webkit-text-fill-color:#abcdef}input::-webkit-"
               "input-placeholder{-webkit-text-fill-color:currentColor}");
  CssNode node = {.tag = "input"};
  Style *base = &b->style[0], hint;
  css_compute(&node, base);
  node.computed = base;
  node.pseudo_element = "placeholder";
  css_compute(&node, &hint);
  for (int i = 0; i < 2; i++) {
    const Style *style = i ? &hint : base;
    assert(style->color == 0x123456);
    field_text(b, n, style, "Search", 4, 2, 128, 24, (TextFont){.size = 16},
               style->color);
    assert(b->scene.ntext == 1 && b->scene.text[0].color == (i ? 0x123456 : 0xabcdef) &&
           !strcmp(b->scene.text[0].text, "Search"));
    layout_scene_restore(b, (LayoutMark){0});
  }
}

static void fields(int variants, int passes) {
  Bundle *b = &bundle;
  Node *n = &b->node[0];
  n->tag = UI_TAG_input;
  char styles[1536][80];
  for (int i = 0; i < variants; i++) {
    snprintf(styles[i], sizeof styles[i], "width:%dpx;color:#%06x", 128 + i,
             0x120000 + i);
  }
  css_reset();
  css_add_text(
      "input.field{padding:3px;border:1px solid "
      "black;font-size:16px;line-height:20px;-webkit-appearance:none;-webkit-user-"
      "select:text;word-wrap:anywhere}input.field::selection{background:#abcdef}input."
      "field::-webkit-input-placeholder{font-size:12px;font-style:italic}");
  unsigned hash = 0;
  unsigned long hits = css_cache_hits();
  clock_t start = clock(), first = start;
  for (int j = 0; j < passes; j++) {
    css_cache_tree(1);
    for (int i = 0; i < variants; i++) {
      CssNode node = {.tag = "input", .classes = "field", .inline_style = styles[i]};
      Style *base = &b->style[0], selection, hint;
      css_compute(&node, base);
      node.computed = base;
      node.pseudo_element = "selection";
      css_compute(&node, &selection);
      node.pseudo_element = "placeholder";
      css_compute(&node, &hint);
      assert(selection.bg == 0xabcdef && base->user_select == USER_SELECT_TEXT &&
             base->overflow_wrap == OVERFLOW_WRAP_ANYWHERE);
      field_text(b, n, &hint, "Search", 4, 2, base->width, 24,
                 (TextFont){.size = hint.size, .italic = hint.italic}, hint.color);
      const AppText *t = &b->scene.text[0];
      assert(b->scene.ntext == 1 && b->scene.npaint == 1 &&
             b->scene.paint[0].kind == PaintText);
      assert(!strcmp(t->text, "Search") && t->color == 0x120000u + (unsigned)i &&
             t->size == 12 && t->italic && t->x == 4 && t->y == 8 &&
             base->width == 128 + i);
      hash = hash * 31u + (unsigned)t->color + (unsigned)base->width;
      layout_scene_restore(b, (LayoutMark){0});
    }
    css_cache_tree(0);
    if (!j) {
      first = clock();
    }
  }
  clock_t end = clock();
  double ms = 1000.0 * (end - start) / CLOCKS_PER_SEC;
  double repeat = 1000.0 * (end - first) / CLOCKS_PER_SEC;
  fprintf(stderr, "%d variants, %lu/%d cache hits\n", variants, css_cache_hits() - hits,
          3 * variants * passes);
  printf("fields-%d %08x %.3f ms\n", variants, hash, ms);
  printf("repeat-%d %08x %.3f ms\n", variants, hash, repeat);
}

int main(void) {
  wrapping("word-wrap:normal", 80, 1);
  wrapping("word-wrap:break-word", 80, 3);
  wrapping("word-wrap:anywhere", 8, 3);
  wrapping("word-wrap:anywhere;white-space:nowrap", 80, 1);
  changed_origin();
  field_fill();
  cache_roundtrip();
  fields(16, 64);
  fields(128, 12);
  fields(256, 12);
  fields(384, 12);
  fields(512, 12);
  fields(768, 12);
  fields(1024, 12);
  fields(1536, 4);
  css_reset();
  return 0;
}
