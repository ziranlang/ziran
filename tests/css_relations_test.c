/* :has() and the style cache: cached styles must equal uncached ones through
 * random tree, class and state changes, and the cache must still be used.
 * Leaving rules out by their names must never lose one that applies, and an
 * element styled in an unfinished tree is styled again whenever that matters. */
#include "../src/app.h"
#include "../src/ui/css/css.h"
#include "../src/ui/css/font.h"
#include "../src/ui/css/internal.h"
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
static void link_nodes(int count) {
  for (int i = 0; i < count; i++) {
    CssNode *css = &items[i].css;
    css->parent = i ? &items[items[i].parent].css : NULL;
    css->previous_sibling = css->next_sibling = css->first_child = NULL;
    css->child_count = css->child_elements = css->child_index = 0;
    css->type_index = css->type_count = 0;
    css->computed = &items[i].style;
  }
  for (int parent = 0; parent < count; parent++) {
    CssNode *last = NULL;
    int children = 0;
    for (int i = parent + 1; i < count; i++) {
      if (items[i].parent != parent) {
        continue;
      }
      CssNode *css = &items[i].css;
      css->previous_sibling = last;
      css->child_index = children++;
      if (last) {
        ((CssNode *)last)->next_sibling = css;
      } else {
        items[parent].css.first_child = css;
      }
      last = css;
    }
    items[parent].css.child_elements = children;
    for (CssNode *css = (CssNode *)items[parent].css.first_child; css;
         css = (CssNode *)css->next_sibling) {
      css->child_count = children;
    }
  }
}

static void link_tree(void) {
  link_nodes(NODES);
}

static void start_tree(void) {
  memset(items, 0, sizeof items);
  for (int i = 0; i < NODES; i++) {
    Item *item = &items[i];
    item->parent =
        i < 2 ? 0 : 1 + (int)roll((unsigned)(i - 1) < 9 ? (unsigned)(i - 1) : 9);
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
          fprintf(stderr,
                  "seed %u round %d node %d <%s class=\"%s\">: cached style differs\n",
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

/* A partial tree refresh styles the changed children without styling the
 * theme owner again. Its declarations can be larger than an ancestry key. */
static void large_theme_reuse(void) {
  css_reset();
  css_add_text(".caption { color: var(--ink) }");
  CssNode page = {.tag = "main", .id = "", .classes = ""};
  CssNode child = {.tag = "p", .id = "", .classes = "caption", .parent = &page};
  char theme[10000];
  memset(theme, ' ', 9000);
  memcpy(theme, "/*", 2);
  memcpy(theme + 8998, "*/", 2);
  page.inline_style = theme;
  for (int i = 0; i < 24; i++) {
    /* Reuse the same address and length, including after token eviction. */
    unsigned color = 0x123400 + i;
    sprintf(theme + 9000, "--ink:#%06x;", color);
    unsigned long before = css_cache_hits();
    for (int pass = 0; pass < 2; pass++) {
      Style style;
      css_cache_tree(1);
      css_compute(&child, &style);
      css_cache_tree(0);
      assert(style.color == color);
    }
    assert(css_cache_hits() == before + 1);
  }
}

/* All four IDs occupy the same low nine hash bits. Only the list and
 * last occur in the sheet. Unrelated cell IDs must not split the cache. */
static void unrelated_cell_ids(void) {
  load("#habit-rows { color:#123456 } #habit-day-1562-1 { color:#abcdef }");
  CssNode cell = {.tag = "button", .id = "habit-day-1258-1"};
  Style result;
  css_compute(&cell, &result);
  unsigned long before = css_cache_hits();
  cell.id = "habit-day-1399-1";
  css_compute(&cell, &result);
  assert(css_cache_hits() == before + 1);
  cell.id = "habit-rows";
  css_compute(&cell, &result);
  assert(result.color == 0x123456);
  cell.id = "habit-day-1562-1";
  css_compute(&cell, &result);
  assert(result.color == 0xabcdef);
}

/* A long mounted list outlives many more descendant styles than the
 * ancestry cache holds. Its repeated siblings still have the same parent. */
static void wide_parent_identity(void) {
  load(".list button { color: var(--ink) }");
  static CssNode rows[4097];
  Style base, result;
  rows[0] = (CssNode){.tag = "section",
                      .classes = "list",
                      .inline_style = "--ink:#123456",
                      .computed = &base};
  css_cache_tree(1);
  css_compute(rows, &base);
  unsigned long before = css_cache_hits();
  for (size_t i = 1; i < sizeof rows / sizeof *rows; i++) {
    rows[i] = (CssNode){.tag = "button", .parent = rows};
    css_compute(&rows[i], &result);
    assert(result.color == 0x123456);
  }
  printf("wide list hits: %lu\n", css_cache_hits() - before);
  assert(css_cache_hits() - before == sizeof rows / sizeof *rows - 2);
  css_cache_tree(0);
}

/* A reused parent may move in the node array when a preceding slide grows.
 * Its children should still hit the entries from the original full build. */
static void moved_parent_identity(void) {
  load(".slide p { color: var(--ink) }");
  Style base, result;
  CssNode parent = {.tag = "section",
                    .classes = "slide",
                    .inline_style = "--ink:#123456",
                    .computed = &base};
  CssNode child = {.tag = "p", .parent = &parent};
  css_cache_tree(1);
  css_compute(&parent, &base);
  uint64_t identity = css_cache_identity(&parent);
  assert(identity);
  css_compute(&child, &result);
  assert(result.color == 0x123456);
  css_cache_tree(0);

  CssNode moved = parent;
  Style retained = base;
  moved.computed = &retained;
  child.parent = &moved;
  css_cache_tree(1);
  unsigned long before = css_cache_hits();
  css_cache_reuse(&moved, identity);
  css_compute(&child, &result);
  assert(css_cache_hits() == before + 1 && result.color == 0x123456);
  css_cache_tree(0);

  css_cache_clear();
  css_cache_tree(1);
  parent.inline_style = "--ink:#abcdef";
  css_compute(&parent, &base);
  assert(css_cache_identity(&parent) != identity);
  child.parent = &parent;
  css_compute(&child, &result);
  assert(result.color == 0xabcdef);
  css_cache_tree(0);
}

/* A miss for each new leaf must see the right inherited variables, even
 * after a theme change at the same node addresses. */
static void sibling_scopes(void) {
  load(".list p { color: var(--ink) }");
  Style base, result;
  CssNode parent = {.tag = "section", .classes = "list", .computed = &base};
  CssNode children[8] = {0};
  for (int pass = 0; pass < 2; pass++) {
    parent.inline_style = pass ? "--ink:#123456" : "--ink:#abcdef";
    css_cache_tree(1);
    css_compute(&parent, &base);
    char widths[8][32];
    for (int i = 0; i < 8; i++) {
      snprintf(widths[i], sizeof widths[i], "width:%dpx", 50 + i);
      children[i] = (CssNode){.tag = "p", .parent = &parent, .inline_style = widths[i]};
      css_compute(&children[i], &result);
      assert(result.color == (pass ? 0x123456 : 0xabcdef));
    }
    css_cache_tree(0);
  }
}

static void random_compound(char *out, int depth) {
  static const char *const tags[] = {"", "", "", "*", "div", "DIV", "input", "body"};
  const char *tag = tags[roll(8)];
  strcat(out, tag);
  unsigned parts = roll(3) + !*tag;
  for (unsigned i = 0; i < parts; i++) {
    const char *name = names[roll(sizeof names / sizeof *names)];
    char *end = out + strlen(out);
    unsigned kind = roll(depth ? 9 : 5);
    if (kind < 3) {
      sprintf(end, ".%s", name);
    } else if (kind == 3) {
      strcpy(end, roll(2) ? "[data-x=\"on\"]" : "[data-x='a].b(']");
    } else if (kind == 4) {
      sprintf(end, roll(2) ? "#%s" : ":not(#%s)", name);
    } else {
      static const char *const lists[] = {":where(", ":is(", ":not(", ":has("};
      strcpy(end, lists[kind - 5]);
      random_compound(out, 0);
      if (!roll(3)) {
        strcat(out, roll(2) ? ", " : " ");
        random_compound(out, 0);
      }
      strcat(out, ")");
    }
  }
}

static void random_selector(char *out) {
  static const char *const joints[] = {" ", " ", " > ", " + ", " ~ ", ", "};
  *out = 0;
  random_compound(out, 1);
  for (unsigned i = roll(4); i; i--) {
    strcat(out, joints[roll(6)]);
    random_compound(out, 1);
  }
  if (!roll(8)) {
    strcat(out, "::before");
  }
}

static void lazy_ancestor_filter(void) {
  CssNode parent = {.tag = "main", .classes = "list"};
  CssNode child = {.tag = "span", .parent = &parent};
  CssAncestors ancestors;
  ancestors.pending = &child;
  CssNodeFilter own;
  css_filter_node(&child, &own);
  const char *rules[] = {"span", ".list button", ".list span", ".other span",
                         "main span"};
  int expected[] = {1, 0, 1, 0, 1};
  for (size_t i = 0; i < sizeof rules / sizeof *rules; i++) {
    CssFilter filter;
    CssSelector *selector = css_selector_compile(rules[i], &filter);
    int spec = 0;
    assert(css_selector_match_filtered(selector, &child, NULL, &own, &ancestors,
                                       &spec) == expected[i]);
    assert(ancestors.pending == (i < 2 ? &child : NULL));
    css_selector_free(selector);
  }
}

static void filtered_selectors_match(void) {
  size_t matches = 0, left_out = 0, pairs = 0;
  css_reset();
  seed = 42;
  for (int round = 0; round < 6000; round++) {
    if (round % 100 == 0) {
      start_tree();
      link_tree();
      for (int i = 2; i < NODES; i++) {
        items[i].css.id = roll(3) ? NULL : names[roll(sizeof names / sizeof *names)];
      }
    }
    char text[2048];
    random_selector(text);
    CssFilter filter;
    CssSelector *selector = css_selector_compile(text, &filter);
    for (int i = 0; i < NODES; i++) {
      CssNode node = items[i].css;
      node.pseudo_element = round % 3 ? NULL : "before";
      CssNodeFilter own;
      CssAncestors ancestors;
      css_filter_node(&node, &own);
      ancestors.pending = &node;
      int plain = 0, filtered = 0;
      int applies = css_selector_match(selector, &node, NULL, &plain);
      int found = css_selector_match_filtered(selector, &node, NULL, &own, &ancestors,
                                              &filtered);
      if (applies != found || plain != filtered ||
          (applies && !css_filter_allows(&filter, &own))) {
        fprintf(stderr, "%s: node %d of round %d is left out\n", text, i, round);
        exit(1);
      }
      pairs++;
      matches += (size_t)applies;
      left_out += !css_filter_allows(&filter, &own);
    }
    css_selector_free(selector);
  }
  assert(matches > pairs / 100 && left_out > pairs / 2);
}

static void unfinished_trees_settle(void) {
  size_t kept = 0, again = 0;
  seed = 7;
  for (int round = 0; round < 1500; round++) {
    char text[16384];
    size_t used = 0;
    for (int i = 0; i < 5; i++) {
      char selector[2048];
      random_selector(selector);
      used += (size_t)sprintf(text + used, "%s { width: %dpx; --r%d: %d }\n", selector,
                              10 + i, i, i);
    }
    load(text);
    start_tree();
    for (int i = 0; i < NODES; i++) {
      link_nodes(i + 1);
      Style style;
      css_compute(&items[i].css, &style);
      items[i].style = style;
    }
    link_tree();
    CssNames names = {0};
    for (int i = 0; i < NODES; i++) {
      css_names_add(&items[i].css, &names);
    }
    int affected[NODES] = {0};
    for (int i = 0; i < NODES; i++) {
      affected[i] = (i && affected[items[i].parent]) ||
                    css_structural_target(&items[i].css, &names);
      Style style;
      css_compute(&items[i].css, &style);
      if (!affected[i] && memcmp(&items[i].style, &style, sizeof style)) {
        fprintf(stderr, "round %d node %d <%s class=\"%s\"> keeps a wrong style:\n%s",
                round, i, items[i].css.tag, items[i].classes, text);
        exit(1);
      }
      items[i].style = style;
      kept += !affected[i];
      again += (size_t)affected[i];
    }
  }
  assert(kept > again / 4 && again > kept / 20);
}

static void focus_on_unrelated_ancestor(void) {
  css_reset();
  css_add_text(".field.selected:focus-within {color: red}");
  CssNode root = {.tag = "main", .classes = "field", .state = CSS_FOCUS_WITHIN};
  assert(!css_cache_state(&root));
  root.classes = "selected";
  assert(!css_cache_state(&root));
  root.classes = "selected field";
  assert(css_cache_state(&root) == CSS_FOCUS_WITHIN);
  css_reset();
}

/* With the sheet and nodes unchanged, each resize invalidates the old style.
 * A second pass at the same size should reuse the new one. */
static void nested_media_resize(void) {
  CssNode card = {.tag = "div", .classes = "card"};
  CssNode label = {.tag = "span", .parent = &card};
  load("span {color:#111111}"
       "@media (width >= 600px) { .card { @media (height >= 400px) {"
       "  & > span {color:#222222}"
       "} } }");
  static const int sizes[][2] = {{599, 400}, {600, 400}, {600, 399},
                                 {800, 600}, {360, 640}};
  for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
    int w = sizes[i][0], h = sizes[i][1];
    css_viewport(w, h);
    unsigned long before = css_cache_hits();
    for (int pass = 0; pass < 2; pass++) {
      Style style;
      css_cache_tree(1);
      css_compute(&label, &style);
      css_cache_tree(0);
      assert(style.color == (w >= 600 && h >= 400 ? 0x222222 : 0x111111));
    }
    assert(css_cache_hits() == before + 1);
  }
}

static void relative_list_scope(void) {
  CssNode root = {.tag = "html"}, body = {.tag = "body", .parent = &root};
  CssNode early = {.tag = "div", .parent = &body};
  CssNode late = {.tag = "section", .parent = &body, .previous_sibling = &early};
  CssNode child = {.tag = "span", .parent = &late, .classes = "mark"};
  root.first_child = &body;
  body.first_child = &early;
  early.next_sibling = &late;
  late.first_child = &child;
  assert(css_match("html:has(.missing, :is(.other, .mark))", &root, NULL));
  assert(css_match("div:has(+ section > .mark)", &early, NULL));
  assert(!css_match("body:has(> .mark)", &body, NULL));
  assert(!css_match("div:has(.mark)", &early, NULL));
  assert(!css_match("html:has(.mark.other)", &root, NULL));
  child.classes = "other mark";
  assert(css_match("html:has(.mark.other)", &root, NULL));
  child.classes = "unmarked";
  assert(!css_match("html:has(.missing, :is(.other, .mark))", &root, NULL));
}

int main(void) {
  unrelated_cell_ids();
  wide_parent_identity();
  relative_list_scope();
  focus_on_unrelated_ancestor();
  lazy_ancestor_filter();
  filtered_selectors_match();
  unfinished_trees_settle();
  for (unsigned start = 1; start <= 12; start++) {
    equal_styles(start * 7919u);
  }
  baseline_uses_cache();
  large_theme_reuse();
  moved_parent_identity();
  sibling_scopes();
  nested_media_resize();
  css_reset();
  puts("css relations: cached and uncached styles agree; baseline styles are reused; "
       "filtered rules match as the others do");
  return 0;
}
