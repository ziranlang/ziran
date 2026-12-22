/* :has() and the style cache: cached styles must equal uncached ones through
 * random tree, class and state changes, and the cache must still be used. */
#include "../src/app.h"
#include "../src/ui/css/css.h"
#include "../src/ui/css/font.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int font_count = 1, font_lengths[BUNDLE_MAX_FONTSTACKS];
static char font_stacks[BUNDLE_MAX_FONTSTACKS][BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];

void css_font_family(Style *style, const char *value) {
  int index = css_font_stack_register(value, &font_count, font_lengths, font_stacks);
  assert(index);
  style->font = index;
  style->flags |= STYLE_FONT;
}

static const char sheet[] =
    "html:has(.mark) * { letter-spacing: 1px }"
    "html:has(.mark) { color: #101010 }"
    "body:has(.a) .b { width: 11px }"
    ".c:has(> .d) { height: 12px }"
    ".c:has(+ .d) { min-width: 13px }"
    ".c:has(~ .e) .q { min-height: 14px }"
    ".a:has(.d) ~ .b { max-width: 15px }"
    ".a:has(.d) + .c { max-height: 16px }"
    ".p:not(:has(.d)) .q { padding-left: 17px }"
    ".r:is(.s:has(.d), .t) .q { padding-right: 18px }"
    ":where(.u:has(input:checked)) .q { padding-top: 19px }"
    ".f:has(:hover) .q { padding-bottom: 20px }"
    ".f:has(:focus) > .b { margin-left: 21px }"
    ".f:has(input:checked) ~ .b .q { margin-right: 22px }"
    "*:has(> .e) { margin-top: 23px }"
    ":is(.a:has(.d) .b) { margin-bottom: 24px }"
    ".g:has(.d):hover .q { border-radius: 25px }"
    ".h:has([data-x=on]):nth-child(2) { border-width: 3px }"
    ".h:not(:has(*)) { opacity: 0.5 }"
    "@scope (.s:has(.d)) { .q { width: 31px } }"
    "@scope (body) to (.t:has(input:checked)) { .r { height: 32px } }"
    "body:has(.mark) { --tone: #123456 }"
    "div:has(> .e) { --tone: #00ffff }"
    "div:has(+ .t) { --tone: #ffff00 }"
    ".v:has(.d) { --tone: #ff0000 }"
    ".w:has(+ .v:has(.e)) { --tone: #00ff00 }"
    ".q { color: var(--tone, #0000ff) }"
    ".b { background-color: var(--tone, #202020) }"
    "div { border-color: var(--tone, #303030) }";

static const char *const names[] = {"a", "b", "c", "d", "e", "f", "g", "h", "mark",
                                    "p", "q", "r", "s", "t", "u", "v", "w"};

enum { NODES = 34, ROUNDS = 400 };

typedef struct {
  CssNode css;
  Style style;
  char classes[128];
  int parent, input;
  CssAttribute attribute;
} Item;

static Item items[NODES];
static unsigned seed;

static unsigned roll(unsigned limit) {
  seed = seed * 1103515245u + 12345u;
  return (seed >> 16) % limit;
}

static void add_class(Item *item) {
  item->classes[0] = 0;
  unsigned count = roll(4);
  for (unsigned i = 0; i < count; i++) {
    if (i) {
      strcat(item->classes, " ");
    }
    strcat(item->classes, names[roll(sizeof names / sizeof *names)]);
  }
}

/* Node 0 is html and node 1 body; a parent always precedes its child. */
static void link_tree(void) {
  for (int i = 0; i < NODES; i++) {
    CssNode *css = &items[i].css;
    css->parent = i ? &items[items[i].parent].css : NULL;
    css->previous_sibling = css->next_sibling = css->first_child = NULL;
    css->child_count = css->child_elements = css->child_index = 0;
    css->type_index = css->type_count = 0;
    css->computed = &items[i].style;
  }
  for (int parent = 0; parent < NODES; parent++) {
    CssNode *last = NULL;
    int count = 0;
    for (int i = parent + 1; i < NODES; i++) {
      if (items[i].parent != parent) {
        continue;
      }
      CssNode *css = &items[i].css;
      css->previous_sibling = last;
      css->child_index = count++;
      if (last) {
        ((CssNode *)last)->next_sibling = css;
      } else {
        items[parent].css.first_child = css;
      }
      last = css;
    }
    items[parent].css.child_elements = count;
    for (CssNode *css = (CssNode *)items[parent].css.first_child; css;
         css = (CssNode *)css->next_sibling) {
      css->child_count = count;
    }
  }
}

static void start_tree(void) {
  memset(items, 0, sizeof items);
  for (int i = 0; i < NODES; i++) {
    Item *item = &items[i];
    item->parent = i < 2 ? 0 : 1 + (int)roll((unsigned)(i - 1) < 9 ? (unsigned)(i - 1) : 9);
    item->input = i > 1 && !roll(6);
    item->css.tag = !i ? "html" : i == 1 ? "body" : item->input ? "input" : "div";
    if (i > 1) {
      add_class(item);
    }
    item->css.classes = item->classes;
    item->css.state = CSS_ENABLED;
    item->attribute = (CssAttribute){"data-x", "off"};
    item->css.attributes = &item->attribute;
    item->css.attribute_count = 1;
  }
}

static void change_tree(void) {
  Item *item = &items[2 + roll(NODES - 2)];
  switch (roll(7)) {
  case 0:
  case 1:
    add_class(item);
    break;
  case 2:
    item->css.state ^= CSS_HOVER;
    break;
  case 3:
    item->css.state ^= CSS_FOCUS;
    break;
  case 4:
    item->css.state ^= CSS_CHECKED;
    break;
  case 5:
    item->attribute.value = strcmp(item->attribute.value, "on") ? "on" : "off";
    break;
  default:
    item->parent = 1 + (int)roll((unsigned)(item - items) - 1);
    break;
  }
}

static void load(const char *text) {
  css_reset();
  css_add_text(text);
}

/* Run the same changes twice: once keeping the cache across every change, once
 * discarding all style state before each node. */
static void equal_styles(unsigned start) {
  static Style cached[ROUNDS][NODES];
  unsigned long before = css_cache_hits();
  for (int cache = 1; cache >= 0; cache--) {
    seed = start;
    start_tree();
    load(sheet);
    for (int round = 0; round < ROUNDS; round++) {
      change_tree();
      link_tree();
      if (cache) {
        css_cache_tree(1);
      }
      for (int i = 0; i < NODES; i++) {
        if (!cache) {
          load(sheet);
        }
        Style style;
        css_compute(&items[i].css, &style);
        items[i].style = style;
        if (cache) {
          cached[round][i] = style;
        } else if (memcmp(&cached[round][i], &style, sizeof style)) {
          fprintf(stderr, "seed %u round %d node %d <%s class=\"%s\">: cached style differs\n",
                  start, round, i, items[i].css.tag, items[i].classes);
          exit(1);
        }
      }
      css_cache_tree(0);
    }
    if (cache) {
      assert(css_cache_hits() > before + ROUNDS);
    }
  }
}

/* An app with Material's CssBaseline must still share and reuse styles. */
static void baseline_uses_cache(void) {
  css_reset();
  css_add_file("modules/mui/material.css");
  seed = 1;
  start_tree();
  for (int i = 2; i < NODES; i++) {
    items[i].parent = 1;
    items[i].input = 0;
    items[i].css.tag = "div";
    strcpy(items[i].classes, i == 2 ? "mui-css-baseline" : "row");
  }
  link_tree();
  unsigned long hits[2];
  for (int pass = 0; pass < 2; pass++) {
    unsigned long before = css_cache_hits();
    css_cache_tree(1);
    for (int i = 0; i < NODES; i++) {
      Style style;
      css_compute(&items[i].css, &style);
      items[i].style = style;
    }
    css_cache_tree(0);
    hits[pass] = css_cache_hits() - before;
  }
  /* Rows after the first are alike; nothing changed before the second pass. */
  assert(hits[0] >= NODES - 5);
  assert(hits[1] == NODES);
}

int main(void) {
  for (unsigned start = 1; start <= 12; start++) {
    equal_styles(start * 7919u);
  }
  baseline_uses_cache();
  css_reset();
  puts("css relations: cached and uncached styles agree; baseline styles are reused");
  return 0;
}
