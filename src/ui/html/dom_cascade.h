/* Which declaration of a page's sheets and style attributes an element gets. */

typedef struct {
  SelectorReader reader;
  Selector *selector;
  Declarations declarations;
  int layer;
} SheetRule;

/* The rules of the sheets in one tree: a document, or what a shadow root holds. The
 * same TEXT in a window of the same size gives the same rules again. */
typedef struct Sheets {
  struct Sheets *next; /* one read before this one */
  Node *root;          /* the tree for which it is being read */
  char *text;
  size_t length;
  double viewport[2];
  SheetRule *rules;
  size_t count, room;
  char *layers[64];
  int layer_count;
} Sheets;

typedef struct {
  size_t rule;
  int weight;
} RuleMatch;

/* What an element has: its matching rules and its style attribute. */
typedef struct {
  Node *node;
  Sheets *sheets;
  uint64_t agent; /* the rules of the browser for it */
  RuleMatch *matches;
  size_t count, room;
  Declarations own;
  double font_size;
} ElementStyle;

typedef struct {
  Node *node;
  double x, y, width, height;              /* of the box within its border */
  double margin[4], border[4], padding[4]; /* top, right, bottom, left */
  double after;                            /* the margin below that collapses */
  double above, baseline; /* its place on a line, and its own last line from its top */
  double right, bottom;   /* how far the contents reach */
  size_t run_start, run_end;
  size_t stop_start, stop_end; /* UTF-16 caret stops for text fragments */
  size_t last;                 /* the box after those inside */
  int level, positioned, inline_level, line;
} LayoutBox;

typedef struct {
  size_t first, last;
  double x;
  int rtl;
} TextRun;

/* How a box lies on its line. */
enum { LINE_NONE, LINE_OPEN, LINE_TEXT, LINE_BASE, LINE_TOP, LINE_BOTTOM };

/* What floats take of the page: to the left up to LEFT_UNTIL, to the right up to
 * RIGHT_UNTIL. A float isn't above TOP, the last one, and all end at END. */
struct Floats {
  double left, right, left_until, right_until, top, end;
};

/* An element that its container places after everything else. */
struct Later {
  Node *node;
  double x, y;
};

/* What has been read and computed since page_open(). Nothing of a program runs between
 * that and page_close(), so that the page can't change. */
static _Thread_local struct {
  int open;

  struct {
    Node *root;
    Sheets *sheets;
  } *trees;

  size_t tree_count, tree_room;
  ElementStyle **styles;
  size_t style_count, style_room;

  struct TextStop {
    size_t offset;
    double x;
    unsigned scalar;
  } *stops;

  size_t stop_count, stop_room;
  TextRun *runs;
  size_t run_count, run_room;
  LayoutBox *boxes;
  size_t box_count, box_room;
  struct Later *later;
  size_t later_count, later_room;
  struct Floats floats;
  double forced[2]; /* the size that the next element to be laid out must have */
  Node *laid_out;
} page;

/* The sheets that have been read, the last one first. */
static _Thread_local Sheets *known_sheets;

static void sheets_free(Sheets *sheets) {
  for (size_t k = 0; k < sheets->count; k++) {
    selector_free(&sheets->rules[k].reader);
    declarations_free(&sheets->rules[k].declarations);
  }
  for (int k = 0; k < sheets->layer_count; k++) {
    free(sheets->layers[k]);
  }
  free(sheets->text);
  free(sheets->rules);
  free(sheets);
}

static void page_close(void) {
  size_t kept = 0;
  for (Sheets **at = &known_sheets; *at;) { /* Eight stay for the next time. */
    Sheets *sheets = *at;
    if (++kept > 8) {
      *at = sheets->next;
      sheets_free(sheets);
    } else {
      at = &sheets->next;
    }
  }
  for (size_t i = 0; i < page.style_count; i++) {
    declarations_free(&page.styles[i]->own);
    free(page.styles[i]->matches);
    free(page.styles[i]);
  }
  free(page.trees);
  free(page.styles);
  free(page.runs);
  free(page.stops);
  free(page.boxes);
  free(page.later);
  memset(&page, 0, sizeof page);
}

/* An error can have ended the last use before its page_close(). */
static void page_open(void) {
  page_close();
  page.open = 1;
}

static _Noreturn void page_error(const char *message) {
  page_close();
  zx_error("%s", message);
}

static void *page_grow(void *items, size_t count, size_t *room, size_t size) {
  if (count < *room) {
    return items;
  }
  size_t wanted = *room ? *room * 2 : 16;
  void *grown = realloc(items, wanted * size);
  if (!grown) {
    page_error("out of memory");
  }
  *room = wanted;
  return grown;
}

/* The property that a logical one means where lines run from left to right. */
static void physical_name(const char *name, char out[64]) {
  static const char *const pairs[][2] = {
      {"inline-start", "left"}, {"inline-end", "right"},  {"block-start", "top"},
      {"block-end", "bottom"},  {"inline-size", "width"}, {"block-size", "height"}};
  snprintf(out, 64, "%s", name);
  int inset = !strncmp(name, "inset-", 6);
  if (!inset && !token_in("inline-size block-size", name) &&
      strncmp(name, "margin-", 7) && strncmp(name, "padding-", 8) &&
      strncmp(name, "border-", 7) && strncmp(name, "min-", 4) &&
      strncmp(name, "max-", 4) && strncmp(name, "scroll-margin-", 14) &&
      strncmp(name, "scroll-padding-", 15)) {
    return;
  }
  for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++) {
    const char *at = strstr(name, pairs[i][0]);
    if (at) {
      snprintf(out, 64, "%.*s%s%s", inset ? 0 : (int)(at - name), name, pairs[i][1],
               at + strlen(pairs[i][0]));
      return;
    }
  }
}

/* Names the logical properties of a rule by the sides that they mean. */
static void physical_names(Declarations *list) {
  for (size_t i = 0; i < list->count; i++) {
    char name[64];
    physical_name(list->items[i].name, name);
    if (strcmp(name, list->items[i].name)) {
      free(list->items[i].name);
      list->items[i].name = css_copy(name);
    }
  }
}

/* Later layers win over earlier ones, and rules outside all layers over both. */
static int layer_number(Sheets *sheets, const char *name, size_t length) {
  for (int i = 0; length && i < sheets->layer_count; i++) {
    if (strlen(sheets->layers[i]) == length &&
        !memcmp(sheets->layers[i], name, length)) {
      return i;
    }
  }
  if (sheets->layer_count == 64) {
    return 63;
  }
  char *copy = calloc(length + 1, 1);
  if (!copy) {
    page_error("out of memory");
  }
  memcpy(copy, name, length);
  sheets->layers[sheets->layer_count] = copy;
  return sheets->layer_count++;
}

static int supports_condition(const char *name, const char *value, void *context) {
  (void)context;
  if (!value) {
    return css_selector_supported(name);
  }
  Declarations some = {0};
  int fits = declare(&some, name, value, 0);
  declarations_free(&some);
  return fits;
}

/* The end of a block whose opening bracket is before AT. */
static char *block_end(char *at) {
  const char *cursor = at;
  CssLexeme token;
  int depth = 1;
  for (;;) {
    css_token_next(&cursor, &token);
    depth += token.kind == '{' ? 1 : token.kind == '}' ? -1 : 0;
    if (token.kind == CSS_TOKEN_EOF || !depth) {
      return (char *)token.start;
    }
  }
}

static void read_sheet(ZxRuntime *r, Sheets *sheets, char *css, int layer,
                       const char *outer);

/* The selector of a rule inside the rule OUTER. */
static char *nested_selector(const char *outer, const char *selector) {
  size_t marks = 1, length = strlen(outer) + 5;
  for (const char *p = selector; *p; p++) {
    marks += *p == '&';
  }
  char *result = calloc(strlen(selector) + marks * length + 2, 1);
  if (!result) {
    page_error("out of memory");
  }
  char *to = result;
  if (marks == 1) {
    to += sprintf(to, ":is(%s) ", outer);
  }
  for (const char *p = selector; *p; p++) {
    if (*p == '&') {
      to += sprintf(to, ":is(%s)", outer);
    } else {
      *to++ = *p;
    }
  }
  return result;
}

static void read_rule(ZxRuntime *r, Sheets *sheets, const char *selector, char *body,
                      int layer) {
  sheets->rules =
      page_grow(sheets->rules, sheets->count, &sheets->room, sizeof *sheets->rules);
  size_t number = sheets->count++;
  SheetRule *rule = &sheets->rules[number];
  *rule = (SheetRule){.layer = layer};
  rule->reader.at = selector;
  selector_advance(&rule->reader);
  rule->selector = selector_list(&rule->reader, 0, 0, CSS_TOKEN_EOF);
  /* Rules inside the rule leave its declarations. */
  const char *cursor = body;
  char *start = body;
  CssLexeme token;
  do {
    css_token_next(&cursor, &token);
    if (token.kind == ';') {
      start = (char *)cursor;
    } else if (token.kind == '{') {
      char *end = block_end((char *)cursor);
      int last = !*end;
      *(char *)token.start = 0;
      *end = 0;
      while (css_blank(*start)) {
        start++;
      }
      if (*start == '@') {
        char *whole = calloc(strlen(start) + strlen(cursor) + 3, 1);
        if (!whole) {
          page_error("out of memory");
        }
        sprintf(whole, "%s{%s}", start, cursor);
        read_sheet(r, sheets, whole, layer, selector);
        free(whole);
      } else {
        char *inner = nested_selector(selector, start);
        read_rule(r, sheets, inner, (char *)cursor, layer);
        free(inner);
      }
      char *after = end + !last;
      memset(start, ' ', (size_t)(after - start));
      cursor = start = after;
    }
  } while (token.kind != CSS_TOKEN_EOF);
  declarations_read(&sheets->rules[number].declarations, body);
  physical_names(&sheets->rules[number].declarations);
}

/* Reads the rules in CSS, which it cuts to pieces. OUTER is the selector of a rule that
 * they are inside of. */
static void read_sheet(ZxRuntime *r, Sheets *sheets, char *css, int layer,
                       const char *outer) {
  const char *cursor = css;
  char *start = css;
  CssLexeme token;
  for (;;) {
    css_token_next(&cursor, &token);
    if (token.kind == CSS_TOKEN_EOF) {
      if (outer && *start) {
        read_rule(r, sheets, outer, start, layer);
      }
      return;
    }
    int statement = token.kind == ';';
    if (!statement && token.kind != '{') {
      continue;
    }
    *(char *)token.start = 0;
    char *name = start + strspn(start, " \t\r\n\f");
    while (!strncmp(name, "/*", 2) || !strncmp(name, "<!--", 4) ||
           !strncmp(name, "-->", 3)) {
      const char *end = *name == '/' ? strstr(name + 2, "*/") : NULL;
      name = end            ? (char *)end + 2
             : *name == '/' ? name + strlen(name)
                            : name + (*name == '<' ? 4 : 3);
      name += strspn(name, " \t\r\n\f");
    }
    char *end = statement ? NULL : block_end((char *)cursor);
    int last = statement || !*end;
    if (end) {
      *end = 0;
    }
    if (!strncasecmp(name, "@layer", 6)) {
      char *at = name + 6;
      int inner = layer;
      do {
        at += strspn(at, " \t\r\n\f,");
        size_t length = strcspn(at, " \t\r\n\f,");
        inner = length || !statement ? layer_number(sheets, at, length) : inner;
        at += length;
      } while (*at);
      if (end) {
        read_sheet(r, sheets, (char *)cursor, inner, outer);
      }
    } else if (end && ((!strncasecmp(name, "@media", 6) &&
                        media_matches(r, sheets->root, name + 6)) ||
                       (!strncasecmp(name, "@supports", 9) &&
                        css_supports_matches(name + 9, supports_condition, NULL)))) {
      read_sheet(r, sheets, (char *)cursor, layer, outer);
    } else if (end && *name != '@' && !outer) {
      read_rule(r, sheets, name, (char *)cursor, layer);
    } else if (end && *name != '@') {
      char *inner = nested_selector(outer, name);
      read_rule(r, sheets, inner, (char *)cursor, layer);
      free(inner);
    }
    if (end) {
      cursor = end + !last;
    }
    start = (char *)cursor;
  }
}

static ZxValue sheet_of(ZxRuntime *, Node *);
static char *sheet_css(ZxRuntime *, ZxValue, Node *);

/* The text of a style or link element that is a sheet of its page, or nothing. */
static char *sheet_text(ZxRuntime *r, Node *node, Node *root) {
  if (node->sheet.type == ZX_USERDATA) { /* A script may have changed it. */
    ZxValue sheet = sheet_of(r, node);
    return sheet.type == ZX_USERDATA ? sheet_css(r, sheet, root) : NULL;
  }
  const char *type = attribute(node, "type");
  if ((!style_element(node) && node->linked_css.type != ZX_STRING) ||
      node->sheet_disabled || !media_matches(r, root, attribute(node, "media")) ||
      (type && *type && strcasecmp(type, "text/css"))) {
    return NULL;
  }
  return zx_to_utf8(r, node->linked_css.type == ZX_STRING ? node->linked_css
                                                          : text_content(r, node));
}

static Sheets *sheets_of(ZxRuntime *r, Node *root) {
  for (size_t i = 0; i < page.tree_count; i++) {
    if (page.trees[i].root == root) {
      return page.trees[i].sheets;
    }
  }
  /* The texts of all sheets, each with a zero at its end. */
  char *text = NULL;
  size_t length = 0, room = 0;
  size_t adopted = root->adopted.type == ZX_ARRAY ? root->adopted.heap->length : 0;
  Node *n = first(root);
  for (size_t i = 0; n || i < adopted; n = n ? following(root, n) : NULL) {
    ZxValue sheet = n ? zx_void() : root->adopted.heap->items[i++];
    char *css = n                                ? sheet_text(r, n, root)
                : list_class(sheet) == CSS_SHEET ? sheet_css(r, sheet, root)
                                                 : NULL;
    size_t size = css ? strlen(css) + 1 : 0;
    if (length + size > room) {
      room = (length + size) * 2;
      char *grown = realloc(text, room);
      if (!grown) {
        page_error("out of memory");
      }
      text = grown;
    }
    if (css) {
      memcpy(text + length, css, size);
      length += size;
      free(css);
    }
  }
  double viewport[] = {viewport_size(r, root, 0), viewport_size(r, root, 1)};
  Sheets **at = &known_sheets, *sheets;
  while (*at && ((*at)->length != length || memcmp((*at)->viewport, viewport, 16) ||
                 (length && memcmp((*at)->text, text, length)))) {
    at = &(*at)->next;
  }
  if (*at) {
    sheets = *at;
    *at = sheets->next;
    free(text);
  } else {
    sheets = calloc(1, sizeof *sheets);
    if (!sheets) {
      page_error("out of memory");
    }
    sheets->root = root;
    sheets->text = text;
    sheets->length = length;
    memcpy(sheets->viewport, viewport, sizeof viewport);
    for (size_t from = 0; from < length; from += strlen(text + from) + 1) {
      char *css = css_copy(text + from);
      read_sheet(r, sheets, css, INT_MAX, NULL);
      free(css);
    }
  }
  sheets->next = known_sheets;
  known_sheets = sheets;
  page.trees =
      page_grow(page.trees, page.tree_count, &page.tree_room, sizeof *page.trees);
  page.trees[page.tree_count].root = root;
  page.trees[page.tree_count++].sheets = sheets;
  return sheets;
}

/* What a browser gives elements by itself, for the tags in the first column that have
 * the attribute in the second one. A later line wins. */
static const struct {
  const char *tags, *attribute, *style;
} agent_rules[] = {
    {"body", NULL,
     "margin-top:8px;margin-right:8px;margin-bottom:8px;margin-left:8px;"},
    {"p dl ul ol dir menu blockquote figure pre xmp listing plaintext", NULL,
     "margin-top:1em;margin-bottom:1em;"},
    {"blockquote figure", NULL, "margin-left:40px;margin-right:40px;"},
    {"ul ol dir menu", NULL, "padding-left:40px;"},
    {"ol", NULL, "list-style-type:decimal;"},
    {"dd", NULL, "margin-left:40px;"},
    {"h1 h2 h3 h4 h5 h6 b strong th", NULL, "font-weight:bold;"},
    {"h1", NULL, "font-size:2em;margin-top:0.67em;margin-bottom:0.67em;"},
    {"h2", NULL, "font-size:1.5em;margin-top:0.83em;margin-bottom:0.83em;"},
    {"h3", NULL, "font-size:1.17em;margin-top:1em;margin-bottom:1em;"},
    {"h4", NULL, "margin-top:1.33em;margin-bottom:1.33em;"},
    {"h5", NULL, "font-size:0.83em;margin-top:1.67em;margin-bottom:1.67em;"},
    {"h6", NULL, "font-size:0.67em;margin-top:2.33em;margin-bottom:2.33em;"},
    {"i em cite var dfn address", NULL, "font-style:italic;"},
    {"u ins", NULL, "text-decoration-line:underline;"},
    {"s strike del", NULL, "text-decoration-line:line-through;"},
    {"small sub sup", NULL, "font-size:smaller;"},
    {"big", NULL, "font-size:larger;"},
    {"sub", NULL, "vertical-align:sub;"},
    {"sup", NULL, "vertical-align:super;"},
    {"mark", NULL, "background-color:yellow;color:black;"},
    {"code kbd samp tt pre xmp listing plaintext", NULL,
     "font-family:monospace;font-size:13px;"},
    {"pre xmp listing plaintext", NULL,
     "white-space-collapse:preserve;text-wrap-mode:nowrap;"},
    {"a area", "href",
     "color:rgb(0, 0, 238);text-decoration-line:underline;cursor:pointer;"},
    {"center", NULL, "text-align:-webkit-center;"},
    {"th", NULL, "text-align:-internal-center;"},
    {"td th", NULL,
     "padding-top:1px;padding-right:1px;padding-bottom:1px;padding-left:1px;"
     "vertical-align:inherit;"},
    {"table", NULL,
     "box-sizing:border-box;text-indent:0px;-webkit-border-horizontal-spacing:2px;"
     "-webkit-border-vertical-spacing:2px;border-top-color:gray;"
     "border-right-color:gray;border-bottom-color:gray;border-left-color:gray;"},
    {"hr", NULL,
     "margin-top:0.5em;margin-bottom:0.5em;margin-left:auto;margin-right:auto;"
     "color:gray;border-top-width:1px;border-right-width:1px;border-bottom-width:1px;"
     "border-left-width:1px;border-top-style:inset;border-right-style:inset;"
     "border-bottom-style:inset;border-left-style:inset;overflow-x:hidden;"
     "overflow-y:hidden;unicode-bidi:isolate;"},
    {"fieldset", NULL,
     "margin-left:2px;margin-right:2px;padding-top:0.35em;padding-right:0.75em;"
     "padding-bottom:0.625em;padding-left:0.75em;border-top-width:2px;"
     "border-right-width:2px;border-bottom-width:2px;border-left-width:2px;"
     "border-top-style:groove;border-right-style:groove;border-bottom-style:groove;"
     "border-left-style:groove;border-top-color:rgb(192, 192, 192);"
     "border-right-color:rgb(192, 192, 192);border-bottom-color:rgb(192, 192, 192);"
     "border-left-color:rgb(192, 192, 192);min-width:min-content;"},
    {"legend", NULL, "padding-left:2px;padding-right:2px;"},
    {"button input select textarea", NULL,
     "font-size:13.3333px;font-family:Arial;font-weight:400;font-style:normal;"
     "color:black;cursor:default;display:inline-block;letter-spacing:normal;"
     "line-height:normal;text-indent:0px;"},
    {"button input", NULL,
     "border-top-width:2px;border-right-width:2px;border-bottom-width:2px;"
     "border-left-width:2px;padding-top:1px;padding-bottom:1px;"},
    {"input", NULL,
     "border-top-style:inset;border-right-style:inset;border-bottom-style:inset;"
     "border-left-style:inset;padding-right:2px;padding-left:2px;cursor:text;"
     "background-color:white;border-top-color:rgb(118, 118, 118);"
     "border-right-color:rgb(118, 118, 118);border-bottom-color:rgb(118, 118, 118);"
     "border-left-color:rgb(118, 118, 118);"},
    {"button", NULL,
     "border-top-style:outset;border-right-style:outset;border-bottom-style:outset;"
     "border-left-style:outset;padding-right:6px;padding-left:6px;text-align:center;"
     "background-color:rgb(239, 239, 239);box-sizing:border-box;"},
    {"textarea", NULL,
     "padding-top:2px;padding-right:2px;padding-bottom:2px;padding-left:2px;"
     "white-space-collapse:preserve;cursor:text;font-family:monospace;resize:both;"
     "background-color:white;overflow-x:auto;overflow-y:auto;"},
    {"textarea select", NULL,
     "border-top-width:1px;border-right-width:1px;border-bottom-width:1px;"
     "border-left-width:1px;border-top-style:solid;border-right-style:solid;"
     "border-bottom-style:solid;border-left-style:solid;"},
    {"select", NULL,
     "box-sizing:border-box;white-space-collapse:preserve;text-wrap-mode:nowrap;"
     "background-color:white;"},
    {"iframe", NULL,
     "border-top-width:2px;border-right-width:2px;border-bottom-width:2px;"
     "border-left-width:2px;border-top-style:inset;border-right-style:inset;"
     "border-bottom-style:inset;border-left-style:inset;"},
    {"dialog", NULL,
     "position:absolute;padding-top:1em;padding-right:1em;padding-bottom:1em;"
     "padding-left:1em;margin-top:auto;margin-right:auto;margin-bottom:auto;"
     "margin-left:auto;left:0px;right:0px;width:fit-content;height:fit-content;"
     "background-color:white;border-top-style:solid;border-right-style:solid;"
     "border-bottom-style:solid;border-left-style:solid;"},
    {"marquee", NULL, "overflow-x:hidden;overflow-y:hidden;"}};

static ElementStyle *style_of(ZxRuntime *r, Node *node) {
  size_t slot = node->style_slot;
  if (slot < page.style_count && page.styles[slot]->node == node) {
    return page.styles[slot];
  }
  ElementStyle *style = calloc(1, sizeof *style);
  page.styles =
      page_grow(page.styles, page.style_count, &page.style_room, sizeof *page.styles);
  if (!style) {
    page_error("out of memory");
  }
  node->style_slot = page.style_count;
  page.styles[page.style_count++] = style;
  style->node = node;
  style->font_size = -1;
  style->sheets = sheets_of(r, tree_root(node));
  for (size_t i = 0; i < sizeof agent_rules / sizeof *agent_rules; i++) {
    if (element_in(node, agent_rules[i].tags) &&
        (!agent_rules[i].attribute || attribute(node, agent_rules[i].attribute))) {
      style->agent |= 1ull << i;
    }
  }
  for (size_t i = 0; i < style->sheets->count; i++) {
    int weight = selectors_weight(r, node, NULL, style->sheets->rules[i].selector);
    if (weight >= 0) {
      style->matches =
          page_grow(style->matches, style->count, &style->room, sizeof(RuleMatch));
      style->matches[style->count++] = (RuleMatch){i, weight};
    }
  }
  declarations_read(&style->own, attribute(node, "style"));
  physical_names(&style->own);
  return style;
}

typedef struct {
  const Declaration *found;
  int own, layer, weight;
} Winner;

/* Whether a shorthand sets the longhand KEY, maybe by a logical name. */
static int has_part(const Shorthand *shorthand, const char *key) {
  char names[MAX_PARTS][64], name[64];
  size_t parts = part_names(shorthand, names);
  for (size_t i = 0; i < parts; i++) {
    physical_name(names[i], name);
    if (!strcmp(name, key)) {
      return 1;
    }
  }
  return 0;
}

static void consider(Winner *winner, const Declarations *list, const char *key, int own,
                     int layer, int weight) {
  for (size_t i = 0; i < list->count; i++) {
    const Declaration *d = &list->items[i];
    int fits = !strcmp(d->name, key);
    if (!fits && !custom_name(key)) {
      fits = (d->whole && has_part(d->whole, key)) ||
             (!strcmp(d->name, "all") && css_wide(d->value) &&
              !token_in("direction unicode-bidi", key)) ||
             (!strcmp(d->name, "timeline-trigger") &&
              !strcmp(key, "timeline-trigger-name"));
    }
    if (!fits) {
      continue;
    }
    const Declaration *old = winner->found;
    int rank = d->important ? -layer : layer,
        old_rank = old && old->important ? -winner->layer : winner->layer;
    int wins = !old                             ? 1
               : d->important != old->important ? d->important
               : own != winner->own             ? own
               : rank != old_rank               ? rank > old_rank
                                                : weight >= winner->weight;
    if (wins) {
      *winner = (Winner){d, own, layer, weight};
    }
  }
}

static int replace_variables(ZxRuntime *r, Node *node, char value[CSS_VALUE],
                             int depth);

/* The first name of each trigger in `timeline-trigger`. */
static void trigger_names(char value[CSS_VALUE]) {
  char names[CSS_VALUE];
  ComputedText out = {names, sizeof names, 0};
  size_t at = 0, length;
  int first = 1;
  *names = 0;
  while ((length = computed_token(value, &at))) {
    if (value[at] == ',') {
      first = 1;
    } else if (first) {
      computed_put(&out, out.length ? ", " : "");
      computed_append(&out, value + at, length);
      first = 0;
    }
    at += length;
  }
  if (out.length) {
    strcpy(value, names);
  }
}

static void find_style(ZxRuntime *r, Node *node, const char *pseudo, const char *key,
                       char out[CSS_VALUE], int depth) {
  Winner winner = {0};
  ElementStyle *style = style_of(r, node);
  const SheetRule *rules = style->sheets->rules;
  if (pseudo) {
    for (size_t i = 0; i < style->sheets->count; i++) {
      int weight = selectors_weight(r, node, pseudo, rules[i].selector);
      if (weight >= 0) {
        consider(&winner, &rules[i].declarations, key, 0, rules[i].layer, weight);
      }
    }
  } else {
    for (size_t i = 0; i < style->count; i++) {
      const SheetRule *rule = &rules[style->matches[i].rule];
      consider(&winner, &rule->declarations, key, 0, rule->layer,
               style->matches[i].weight);
    }
    consider(&winner, &style->own, key, 1, INT_MAX, INT_MAX);
  }
  *out = 0;
  if (!winner.found) {
    return;
  }
  snprintf(out, CSS_VALUE, "%s", winner.found->value);
  if (!strcmp(winner.found->name, "timeline-trigger") &&
      strcmp(key, "timeline-trigger")) {
    trigger_names(out);
  }
  if (!strstr(out, "var(")) {
    return;
  }
  if (!replace_variables(r, node, out, depth + 1)) {
    strcpy(out, custom_name(key) ? "" : "unset");
    return;
  }
  char name[64];
  Declarations parts = {0};
  const Shorthand *from = winner.found->pending;
  if (!custom_name(key) &&
      !declare(&parts, from ? from->name : winner.found->name, out, 0)) {
    strcpy(out, "unset");
  } else if (!custom_name(key)) {
    const Declaration *part = NULL;
    for (size_t i = 0; i < parts.count && !part; i++) {
      physical_name(parts.items[i].name, name);
      part = strcmp(name, key) ? NULL : &parts.items[i];
    }
    snprintf(out, CSS_VALUE, "%s", part ? part->value : "unset");
  }
  declarations_free(&parts);
}

/* The value that the page gives a property of NODE, or of its part; empty if none. */
static void author_style(ZxRuntime *r, Node *node, const char *pseudo, const char *key,
                         char out[CSS_VALUE]) {
  int alone = !page.open;
  if (alone) {
    page_open();
  }
  find_style(r, node, pseudo, key, out, 0);
  if (alone) {
    page_close();
  }
}

/* The value of the custom property NAME of an element or of one around it. */
/* What CSS.registerProperty said about a property of the page: its syntax, whether it
 * is inherited, and its first value. Else void. */
static int properties_registered;

static ZxValue registered_property(ZxRuntime *r, Node *node, const char *name) {
  if (!properties_registered) {
    return zx_void();
  }
  ZxValue all = field(r, shown_root(node)->self, "[[properties]]");
  return all.type == ZX_OBJECT ? field(r, all, name) : zx_void();
}

static int custom_value(ZxRuntime *r, Node *node, const char *name, char out[CSS_VALUE],
                        int depth) {
  ZxValue known = registered_property(r, node, name);
  char *syntax = known.type == ZX_ARRAY ? zx_to_utf8(r, known.heap->items[0]) : NULL;
  for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = shown_parent(p)) {
    find_style(r, p, NULL, name, out, depth);
    if (!strcasecmp(out, "initial")) {
      break;
    }
    if (*out && !css_wide(out) && (!syntax || css_syntax_accepts(out, syntax) == 1)) {
      free(syntax);
      return 1;
    }
    if (syntax && !zx_truth(known.heap->items[1]) && strcasecmp(out, "inherit")) {
      break;
    }
  }
  *out = 0;
  free(syntax);
  if (known.type == ZX_ARRAY && known.heap->items[2].type == ZX_STRING) {
    char *first = zx_to_utf8(r, known.heap->items[2]);
    snprintf(out, CSS_VALUE, "%s", first);
    free(first);
    return 1;
  }
  return 0;
}

/* Puts the values in for var(…). Returns 0 if one has none. */
static int replace_variables(ZxRuntime *r, Node *node, char value[CSS_VALUE],
                             int depth) {
  char text[CSS_VALUE];
  ComputedText out = {text, sizeof text, 0};
  const char *at = value;
  *text = 0;
  if (depth > 12) {
    return 0;
  }
  for (;;) {
    const char *call = strstr(at, "var(");
    if (!call) {
      computed_put(&out, at);
      break;
    }
    computed_append(&out, at, (size_t)(call - at));
    const char *end = closing(call + 3, call + strlen(call));
    const char *name = call + 4 + strspn(call + 4, " \t\r\n\f");
    size_t length = strcspn(name, " \t\r\n\f,)");
    char key[64], own[CSS_VALUE];
    snprintf(key, sizeof key, "%.*s", (int)length, name);
    const char *comma = name + length + strspn(name + length, " \t\r\n\f");
    if (custom_value(r, node, key, own, depth)) {
      computed_put(&out, own);
    } else if (*comma == ',' && comma < end) {
      comma += 1 + strspn(comma + 1, " \t\r\n\f");
      snprintf(own, sizeof own, "%.*s", (int)(end - comma), comma);
      if (!replace_variables(r, node, own, depth + 1)) {
        return 0;
      }
      computed_put(&out, own);
    } else {
      return 0;
    }
    at = end + (*end != 0);
  }
  strcpy(value, text);
  return 1;
}

/* What old attributes such as `border` and `cellpadding` say of the property KEY. */
static void hint_style(Node *node, const char *key, char out[CSS_VALUE]) {
  static const struct {
    const char *tags, *attribute, *key;
    char kind; /* a number of pixels, a word or a color */
  } hints[] = {{"table", "cellspacing", "-webkit-border-horizontal-spacing", 'n'},
               {"table", "cellspacing", "-webkit-border-vertical-spacing", 'n'},
               {"td th", "valign", "vertical-align", 'w'},
               {"tr tbody thead tfoot", "valign", "vertical-align", 'w'},
               {"td th tr p div h1 h2 h3 h4 h5 h6", "align", "text-align", 'w'},
               {"body table td th tr", "bgcolor", "background-color", 'c'},
               {"body", "text", "color", 'c'},
               {"font", "color", "color", 'c'},
               {"font", "face", "font-family", 'w'},
               {"img video iframe", "hspace", "margin-left", 'n'},
               {"img video iframe", "hspace", "margin-right", 'n'},
               {"img video iframe", "vspace", "margin-top", 'n'},
               {"img video iframe", "vspace", "margin-bottom", 'n'}};

  int border = !strncmp(key, "border-", 7) &&
               (computed_ends_with(key, "-width") || computed_ends_with(key, "-style")),
      padding = !strncmp(key, "padding-", 8);
  Node *table = !(border || padding)        ? NULL
                : element_in(node, "table") ? (border ? node : NULL)
                : element_in(node, "td th") ? ancestor(node, "table")
                                            : NULL;
  const char *raw = table ? attribute(table, border ? "border" : "cellpadding") : NULL;
  if (raw) {
    double size = number_attr(table, border ? "border" : "cellpadding", border);
    if (padding) {
      ascii_snprintf(out, CSS_VALUE, "%.6gpx", size);
    } else if (size > 0 && computed_ends_with(key, "-style")) {
      strcpy(out, table == node ? "outset" : "inset");
    } else if (size > 0 && !strstr(key, "image")) {
      ascii_snprintf(out, CSS_VALUE, "%.6gpx", table == node ? size : 1);
    }
  }
  for (size_t i = 0; i < sizeof hints / sizeof *hints; i++) {
    if (strcmp(key, hints[i].key) || !element_in(node, hints[i].tags) ||
        !(raw = attribute(node, hints[i].attribute))) {
      continue;
    }
    unsigned color, alpha;
    if (hints[i].kind == 'n') {
      ascii_snprintf(out, CSS_VALUE, "%.6gpx",
                     number_attr(node, hints[i].attribute, 0));
    } else if (hints[i].kind == 'w' || css_color(raw, NULL, NULL, &color, &alpha)) {
      css_normal(key, raw, strlen(raw), out);
    }
  }
}

static void agent_style(ZxRuntime *r, Node *node, const char *key,
                        char out[CSS_VALUE]) {
  size_t length = strlen(key);
  const ElementStyle *style = style_of(r, node);
  *out = 0;
  if (token_in("ul ol dir menu", node->html.name)) {
    int depth = 0;
    for (Node *p = parent(node); p && p->html.type == HTML_ELEMENT; p = parent(p)) {
      depth += element_in(p, "ul ol dir menu");
    }
    if (depth && token_in("margin-top margin-bottom", key)) {
      strcpy(out, "0px");
      return;
    }
    if (depth && !strcmp(key, "list-style-type") && !element_in(node, "ol")) {
      strcpy(out, depth == 1 ? "circle" : "square");
      return;
    }
  }
  if (node->modal && !strcmp(key, "position")) {
    strcpy(out, "fixed");
    return;
  }
  for (size_t i = 0; i < sizeof agent_rules / sizeof *agent_rules; i++) {
    if (!(style->agent >> i & 1)) {
      continue;
    }
    for (const char *at = agent_rules[i].style; *at; at += strcspn(at, ";") + 1) {
      if (!strncmp(at, key, length) && at[length] == ':') {
        at += length + 1;
        snprintf(out, CSS_VALUE, "%.*s", (int)strcspn(at, ";"), at);
      }
    }
  }
  hint_style(node, key, out);
}
