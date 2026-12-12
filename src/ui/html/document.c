#include "internal.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
  INITIAL,
  BEFORE_HTML,
  BEFORE_HEAD,
  IN_HEAD,
  IN_HEAD_NOSCRIPT,
  AFTER_HEAD,
  IN_BODY,
  IN_TEMPLATE,
  AFTER_BODY,
  AFTER_AFTER_BODY,
  IN_FRAMESET,
  AFTER_FRAMESET,
  AFTER_AFTER_FRAMESET
} HtmlInsertionMode;

typedef struct HtmlFormatting {
  HtmlTreeNode *element;
  struct HtmlFormatting *previous;
  struct HtmlFormatting *next;
} HtmlFormatting;

typedef enum {
  TEMPLATE_INITIAL,
  TEMPLATE_BODY,
  TEMPLATE_TABLE,
  TEMPLATE_COLUMNS,
  TEMPLATE_SECTION,
  TEMPLATE_ROW
} HtmlTemplateMode;

typedef struct HtmlTemplate {
  HtmlTreeNode *element;
  HtmlInsertionMode return_mode;
  HtmlTemplateMode mode;
  struct HtmlTemplate *previous;
} HtmlTemplate;

typedef struct {
  HtmlParser *parser;
  HtmlTreeNode *open;
  HtmlTreeNode *html;
  HtmlTreeNode *head;
  HtmlTreeNode *body;
  HtmlTreeNode *form;
  HtmlTreeNode *text_element;
  const HtmlNode *context;
  const HtmlNode *context_form;
  HtmlFormatting *formatting_first;
  HtmlFormatting *formatting_last;
  HtmlTemplate *templates;
  HtmlInsertionMode mode;
  int ignore_line_feed;
} HtmlTree;

static int listed(const char *name, const char *const *names) {
  if (!name) {
    return 0;
  }
  for (size_t i = 0; names[i]; i++) {
    if (!strcmp(name, names[i])) {
      return 1;
    }
  }
  return 0;
}

#define ONE_OF(name, ...) listed(name, (const char *const[]){__VA_ARGS__, NULL})

static int named(const HtmlTreeNode *node, const char *name) {
  return node && node->node.type == HTML_ELEMENT && !strcmp(node->node.name, name);
}

static int token_is(HtmlToken token, HtmlTokenType type, const char *name) {
  return token.type == type && !strcmp(token.name, name);
}

static HtmlTreeNode *root(const HtmlTree *tree) {
  return &tree->parser->document->root;
}

static void detach_node(HtmlTreeNode *node) {
  HtmlTreeNode *parent = (HtmlTreeNode *)node->node.parent;
  if (!parent) {
    return;
  }
  HtmlTreeNode *next = (HtmlTreeNode *)node->node.next_sibling;
  if (node->previous_sibling) {
    node->previous_sibling->node.next_sibling = node->node.next_sibling;
  } else {
    parent->node.first_child = node->node.next_sibling;
  }
  if (next) {
    next->previous_sibling = node->previous_sibling;
  } else {
    parent->last_child = node->previous_sibling;
  }
  node->node.parent = NULL;
  node->node.next_sibling = NULL;
  node->previous_sibling = NULL;
}

static void insert_child(HtmlTreeNode *parent, HtmlTreeNode *child,
                         HtmlTreeNode *before) {
  if (parent->node.template_content) {
    parent = (HtmlTreeNode *)parent->node.template_content;
  }
  detach_node(child);
  HtmlTreeNode *previous = before ? before->previous_sibling : parent->last_child;
  child->previous_sibling = previous;
  child->node.parent = &parent->node;
  child->node.next_sibling = before ? &before->node : NULL;
  if (previous) {
    previous->node.next_sibling = &child->node;
  } else {
    parent->node.first_child = &child->node;
  }
  if (before) {
    before->previous_sibling = child;
  } else {
    parent->last_child = child;
  }
}

static HtmlTreeNode *new_node(HtmlTree *tree, HtmlNodeType type, HtmlToken token,
                              HtmlTreeNode *parent, HtmlTreeNode *before) {
  HtmlTreeNode *node = html_allocate(tree->parser, sizeof *node);
  *node = (HtmlTreeNode){.node = {.type = type,
                                  .name = token.name,
                                  .public_id = token.public_id,
                                  .system_id = token.system_id,
                                  .data = token.data,
                                  .data_length = token.data_length,
                                  .attributes = token.attributes}};
  insert_child(parent, node, before);
  return node;
}

static HtmlTreeNode *insert_element(HtmlTree *tree, HtmlToken token,
                                    HtmlTreeNode *parent, HtmlTreeNode *before,
                                    int push) {
  HtmlTreeNode *node = new_node(tree, HTML_ELEMENT, token, parent, before);
  if (push) {
    node->open_parent = tree->open;
    node->inside_foreign = tree->open->inside_foreign || tree->open->node.ns;
    tree->open = node;
  }
  return node;
}

static HtmlTreeNode *implied_element(HtmlTree *tree, const char *name,
                                     HtmlTreeNode *parent) {
  return insert_element(tree, (HtmlToken){.name = name}, parent, NULL, 1);
}

static void append_text(HtmlTree *tree, const char *text, size_t length,
                        HtmlTreeNode *parent, HtmlTreeNode *before) {
  if (!length) {
    return;
  }
  if (parent->node.template_content) {
    parent = (HtmlTreeNode *)parent->node.template_content;
  }
  HtmlTreeNode *node = before ? before->previous_sibling : parent->last_child;
  if (!node || node->node.type != HTML_TEXT) {
    node = new_node(tree, HTML_TEXT, (HtmlToken){0}, parent, before);
  }
  size_t previous_length = node->node.data_length;
  if (length >= SIZE_MAX - previous_length) {
    longjmp(tree->parser->allocation_failure, 1);
  }
  size_t total = previous_length + length + 1;
  char *content = (char *)node->node.data;
  if (total > node->text_capacity) {
    size_t capacity = total > SIZE_MAX / 2 ? total : total * 2;
    content = html_allocate(tree->parser, capacity);
    if (previous_length) {
      memcpy(content, node->node.data, previous_length);
    }
    node->node.data = content;
    node->text_capacity = capacity;
  }
  memcpy(content + previous_length, text, length);
  node->node.data_length = previous_length + length;
  content[node->node.data_length] = 0;
}

static void merge_attributes(HtmlTreeNode *node, HtmlAttribute *attributes) {
  const HtmlAttribute **slot = &node->node.attributes;
  while (*slot) {
    slot = &((HtmlAttribute *)*slot)->next;
  }
  for (HtmlAttribute *attribute = attributes; attribute;) {
    HtmlAttribute *next = (HtmlAttribute *)attribute->next;
    if (!html_element_attribute(&node->node, attribute->name)) {
      attribute->next = NULL;
      *slot = attribute;
      slot = &attribute->next;
    }
    attribute = next;
  }
}

static int void_element(const char *name) {
  return ONE_OF(name, "area", "base", "basefont", "bgsound", "br", "col", "embed",
                "frame", "hr", "img", "input", "keygen", "param", "link", "meta",
                "source", "track", "wbr");
}

static int paragraph_break(const char *name) {
  return ONE_OF(name, "address", "article", "aside", "blockquote", "details", "dialog",
                "div", "dl", "fieldset", "figcaption", "figure", "footer", "form", "h1",
                "h2", "h3", "h4", "h5", "h6", "header", "hgroup", "hr", "li", "main",
                "menu", "nav", "ol", "p", "pre", "search", "section", "summary",
                "table", "ul");
}

static int scope_boundary(const char *name) {
  return ONE_OF(name, "applet", "caption", "html", "table", "td", "th", "marquee",
                "object", "select", "template");
}

static int special_element(const char *name) {
  return paragraph_break(name) ||
         ONE_OF(name, "applet", "area", "base", "basefont", "bgsound", "body", "br",
                "button", "caption", "center", "col", "colgroup", "dd", "dir", "dt",
                "embed", "frame", "frameset", "head", "html", "iframe", "img", "input",
                "keygen", "link", "listing", "marquee", "meta", "noembed", "noframes",
                "noscript", "object", "param", "plaintext", "script", "select",
                "source", "style", "tbody", "td", "template", "textarea", "tfoot", "th",
                "thead", "title", "tr", "track", "wbr", "xmp");
}

static int formatting_element(const char *name) {
  return ONE_OF(name, "a", "b", "big", "code", "em", "font", "i", "nobr", "s", "small",
                "strike", "strong", "tt", "u");
}

static int formatting_boundary(const char *name) {
  return ONE_OF(name, "applet", "caption", "marquee", "object", "td", "th", "template");
}

static HtmlTreeNode **open_link(HtmlTree *tree, HtmlTreeNode *element) {
  HtmlTreeNode **link = &tree->open;
  while (*link && *link != element) {
    link = &(*link)->open_parent;
  }
  return link;
}

static int in_scope(HtmlTree *tree, HtmlTreeNode *element) {
  for (HtmlTreeNode *node = tree->open; node; node = node->open_parent) {
    if (node == element) {
      return 1;
    }
    if (scope_boundary(node->node.name)) {
      break;
    }
  }
  return 0;
}

static HtmlFormatting *formatting_entry(HtmlTree *tree, HtmlTreeNode *element) {
  for (HtmlFormatting *entry = tree->formatting_last; entry; entry = entry->previous) {
    if (entry->element == element) {
      return entry;
    }
  }
  return NULL;
}

static HtmlFormatting *find_formatting(HtmlTree *tree, const char *name) {
  for (HtmlFormatting *entry = tree->formatting_last; entry && entry->element;
       entry = entry->previous) {
    if (named(entry->element, name)) {
      return entry;
    }
  }
  return NULL;
}

static void remove_formatting(HtmlTree *tree, HtmlFormatting *entry) {
  if (entry->previous) {
    entry->previous->next = entry->next;
  } else {
    tree->formatting_first = entry->next;
  }
  if (entry->next) {
    entry->next->previous = entry->previous;
  } else {
    tree->formatting_last = entry->previous;
  }
}

static void insert_formatting(HtmlTree *tree, HtmlFormatting *entry,
                              HtmlFormatting *previous) {
  HtmlFormatting *next = previous ? previous->next : tree->formatting_first;
  *entry =
      (HtmlFormatting){.element = entry->element, .previous = previous, .next = next};
  if (previous) {
    previous->next = entry;
  } else {
    tree->formatting_first = entry;
  }
  if (next) {
    next->previous = entry;
  } else {
    tree->formatting_last = entry;
  }
}

static int same_formatting(const HtmlTreeNode *left, const HtmlTreeNode *right) {
  if (strcmp(left->node.name, right->node.name)) {
    return 0;
  }
  size_t left_count = 0;
  size_t right_count = 0;
  for (const HtmlAttribute *attribute = left->node.attributes; attribute;
       attribute = attribute->next) {
    const char *other = html_element_attribute(&right->node, attribute->name);
    if (!other || strcmp(attribute->value, other)) {
      return 0;
    }
    left_count++;
  }
  for (const HtmlAttribute *attribute = right->node.attributes; attribute;
       attribute = attribute->next) {
    right_count++;
  }
  return left_count == right_count;
}

static void push_formatting(HtmlTree *tree, HtmlTreeNode *element) {
  if (element) {
    size_t matches = 0;
    HtmlFormatting *earliest = NULL;
    for (HtmlFormatting *entry = tree->formatting_last; entry && entry->element;
         entry = entry->previous) {
      if (same_formatting(element, entry->element)) {
        matches++;
        earliest = entry;
      }
    }
    if (matches >= 3) {
      remove_formatting(tree, earliest);
    }
  }
  HtmlFormatting *entry = html_allocate(tree->parser, sizeof *entry);
  *entry = (HtmlFormatting){.element = element};
  insert_formatting(tree, entry, tree->formatting_last);
}

static void clear_formatting(HtmlTree *tree) {
  while (tree->formatting_last) {
    HtmlFormatting *entry = tree->formatting_last;
    remove_formatting(tree, entry);
    if (!entry->element) {
      break;
    }
  }
}

static void clear_closed_formatting(HtmlTree *tree, HtmlTreeNode *remaining) {
  for (HtmlTreeNode *node = tree->open; node && node != remaining;
       node = node->open_parent) {
    if (formatting_boundary(node->node.name)) {
      clear_formatting(tree);
    }
  }
}

static HtmlTreeNode *find_open(HtmlTree *tree, const char *name, int button_scope) {
  for (HtmlTreeNode *node = tree->open; node; node = node->open_parent) {
    if (named(node, name)) {
      return node;
    }
    if (scope_boundary(node->node.name) || (button_scope && named(node, "button"))) {
      break;
    }
  }
  return NULL;
}

static void close_through(HtmlTree *tree, HtmlTreeNode *node) {
  if (node && (!tree->context || node != tree->html)) {
    tree->open = node->open_parent;
  }
}

static void implied_end_tags_except(HtmlTree *tree, const char *except) {
  while (tree->open && (!except || !named(tree->open, except)) &&
         ONE_OF(tree->open->node.name, "dd", "dt", "li", "optgroup", "option", "p",
                "rb", "rp", "rt", "rtc")) {
    close_through(tree, tree->open);
  }
}

static void close_list_item(HtmlTree *tree, const char *name) {
  for (HtmlTreeNode *node = tree->open; node; node = node->open_parent) {
    const char *tag = node->node.name;
    if (named(node, name) || (ONE_OF(name, "dt", "dd") && ONE_OF(tag, "dt", "dd"))) {
      close_through(tree, node);
      return;
    }
    if (scope_boundary(tag) ||
        (paragraph_break(tag) && !ONE_OF(tag, "address", "div", "p"))) {
      return;
    }
  }
}

static void start_text_element(HtmlTree *tree, HtmlTreeNode *node, int references) {
  tree->text_element = node;
  tree->parser->text_element = node->node.name;
  tree->parser->text_references = references;
  tree->parser->text_fragment = named(node, "plaintext");
  tree->ignore_line_feed = named(node, "textarea");
}

static void start_template(HtmlTree *tree, HtmlToken token, HtmlTreeNode *parent) {
  HtmlTreeNode *node = insert_element(tree, token, parent, NULL, 1);
  HtmlTreeNode *content = html_allocate(tree->parser, sizeof *content);
  *content = (HtmlTreeNode){.node = {.type = HTML_DOCUMENT_FRAGMENT}};
  node->node.template_content = &content->node;
  HtmlTemplate *state = html_allocate(tree->parser, sizeof *state);
  *state = (HtmlTemplate){
      .element = node, .return_mode = tree->mode, .previous = tree->templates};
  tree->templates = state;
  tree->mode = IN_TEMPLATE;
  push_formatting(tree, NULL);
}

static void close_template(HtmlTree *tree) {
  HtmlTemplate *state = tree->templates;
  if (!state || (tree->context && state->element == tree->html)) {
    return;
  }
  tree->open = state->element->open_parent;
  clear_formatting(tree);
  tree->templates = state->previous;
  tree->mode = state->return_mode;
}

static int head_element(HtmlTree *tree, HtmlToken token, HtmlTreeNode *parent) {
  if (token.type != HTML_TOKEN_START) {
    return 0;
  }
  if (ONE_OF(token.name, "base", "basefont", "bgsound", "link", "meta")) {
    insert_element(tree, token, parent, NULL, 0);
    return 1;
  }
  if (!strcmp(token.name, "template")) {
    start_template(tree, token, parent);
    return 1;
  }
  if (ONE_OF(token.name, "title", "style", "script", "noframes")) {
    HtmlTreeNode *node = insert_element(tree, token, parent, NULL, 1);
    start_text_element(tree, node, named(node, "title"));
    return 1;
  }
  return 0;
}

static HtmlTreeNode *open_table(HtmlTree *tree, int within_cell) {
  for (HtmlTreeNode *node = tree->open; node; node = node->open_parent) {
    if (named(node, "table")) {
      return node;
    }
    if (tree->templates && node == tree->templates->element &&
        tree->templates->mode >= TEMPLATE_TABLE) {
      return node;
    }
    if (named(node, "template") || named(node, "caption") ||
        (!within_cell && ONE_OF(node->node.name, "td", "th"))) {
      return NULL;
    }
  }
  if (tree->context &&
      ONE_OF(tree->context->name, "table", "tbody", "tfoot", "thead", "tr")) {
    return tree->html;
  }
  return NULL;
}

static const char *table_context_name(const HtmlTree *tree, const HtmlTreeNode *node) {
  if (tree->templates && node == tree->templates->element) {
    switch (tree->templates->mode) {
    case TEMPLATE_TABLE:
      return "table";
    case TEMPLATE_COLUMNS:
      return "colgroup";
    case TEMPLATE_SECTION:
      return "tbody";
    case TEMPLATE_ROW:
      return "tr";
    case TEMPLATE_INITIAL:
    case TEMPLATE_BODY:
      break;
    }
  }
  return tree->context && node == tree->html ? tree->context->name : node->node.name;
}

static int table_section(const char *name) {
  return ONE_OF(name, "tbody", "tfoot", "thead");
}

static int table_token(HtmlTree *tree, HtmlToken token, HtmlTreeNode *table) {
  if (!table || (token.type != HTML_TOKEN_START && token.type != HTML_TOKEN_END)) {
    return 0;
  }
  const char *name = token.name;
  int cell = ONE_OF(name, "td", "th");
  int row = !strcmp(name, "tr");
  int section = table_section(name);
  if (token.type == HTML_TOKEN_END) {
    if (!cell && !row && !section && !ONE_OF(name, "table", "colgroup")) {
      return 0;
    }
    for (HtmlTreeNode *node = tree->open; node != table->open_parent;
         node = node->open_parent) {
      if (named(node, name)) {
        clear_closed_formatting(tree, node->open_parent);
        close_through(tree, node);
        break;
      }
    }
    return 1;
  }
  if (cell || row || section || ONE_OF(name, "caption", "col", "colgroup")) {
    const char *context = table_context_name(tree, table);
    if ((table_section(context) && !cell && !row) ||
        (!strcmp(context, "tr") && !cell)) {
      clear_closed_formatting(tree, table);
      tree->open = table;
      return 1;
    }
    HtmlTreeNode *target = table;
    for (HtmlTreeNode *node = tree->open; node != table; node = node->open_parent) {
      if ((cell && named(node, "tr")) ||
          ((cell || row) && table_section(node->node.name)) ||
          (!strcmp(name, "col") && named(node, "colgroup"))) {
        target = node;
        break;
      }
    }
    clear_closed_formatting(tree, target);
    tree->open = target;
    if ((cell || row) && tree->open == table && !table_section(context) &&
        strcmp(context, "tr")) {
      implied_element(tree, "tbody", tree->open);
    }
    if (cell && strcmp(table_context_name(tree, tree->open), "tr")) {
      implied_element(tree, "tr", tree->open);
    }
    if (!strcmp(name, "col") && !named(tree->open, "colgroup")) {
      implied_element(tree, "colgroup", tree->open);
    }
    insert_element(tree, token, tree->open, NULL, !void_element(name));
    if (cell || !strcmp(name, "caption")) {
      push_formatting(tree, NULL);
    }
    return 1;
  }
  return 0;
}

static int table_children(const HtmlTree *tree, const HtmlTreeNode *node) {
  return ONE_OF(table_context_name(tree, node), "table", "colgroup", "tbody", "tfoot",
                "thead", "tr");
}

static void insertion_location(HtmlTree *tree, HtmlTreeNode *target,
                               HtmlTreeNode **parent, HtmlTreeNode **before) {
  *parent = target;
  *before = NULL;
  if (!table_children(tree, target)) {
    return;
  }
  HtmlTreeNode *table = open_table(tree, 1);
  if (table && table != tree->html && !named(table, "template") && table->node.parent) {
    *parent = (HtmlTreeNode *)table->node.parent;
    *before = table;
  } else if (table) {
    *parent = table;
  }
}

static HtmlTreeNode *clone_element(HtmlTree *tree, const HtmlTreeNode *original) {
  HtmlTreeNode *node = html_allocate(tree->parser, sizeof *node);
  *node = (HtmlTreeNode){.node = {.type = HTML_ELEMENT,
                                  .name = original->node.name,
                                  .attributes = original->node.attributes}};
  return node;
}

static void reconstruct_formatting(HtmlTree *tree) {
  HtmlFormatting *entry = tree->formatting_last;
  if (!entry || !entry->element || *open_link(tree, entry->element)) {
    return;
  }
  while (entry->previous && entry->previous->element &&
         !*open_link(tree, entry->previous->element)) {
    entry = entry->previous;
  }
  for (; entry; entry = entry->next) {
    HtmlTreeNode *parent;
    HtmlTreeNode *before;
    insertion_location(tree, tree->open, &parent, &before);
    HtmlTreeNode *node = clone_element(tree, entry->element);
    insert_child(parent, node, before);
    node->open_parent = tree->open;
    tree->open = node;
    entry->element = node;
  }
}

static void generic_end(HtmlTree *tree, const char *name) {
  for (HtmlTreeNode *node = tree->open; node; node = node->open_parent) {
    if (named(node, name)) {
      close_through(tree, node);
      return;
    }
    if (special_element(node->node.name)) {
      return;
    }
  }
}

/* The stack follows parser ancestry, which can differ from DOM ancestry after
 * adoption. Clones therefore replace stack/list entries independently of moving
 * tree children; popped formatting entries remain available for reconstruction. */
static void adopt_formatting(HtmlTree *tree, const char *name) {
  if (named(tree->open, name) && !formatting_entry(tree, tree->open)) {
    close_through(tree, tree->open);
    return;
  }
  for (size_t outer = 0; outer < 8; outer++) {
    HtmlFormatting *entry = find_formatting(tree, name);
    if (!entry) {
      generic_end(tree, name);
      return;
    }
    HtmlTreeNode *formatting = entry->element;
    HtmlTreeNode **formatting_link = open_link(tree, formatting);
    if (!*formatting_link) {
      remove_formatting(tree, entry);
      return;
    }
    if (!in_scope(tree, formatting)) {
      return;
    }
    HtmlTreeNode *furthest = NULL;
    for (HtmlTreeNode *node = tree->open; node != formatting;
         node = node->open_parent) {
      if (special_element(node->node.name)) {
        furthest = node;
      }
    }
    if (!furthest) {
      close_through(tree, formatting);
      remove_formatting(tree, entry);
      return;
    }
    HtmlTreeNode *ancestor = formatting->open_parent;
    HtmlFormatting *bookmark = entry->previous;
    int bookmark_moved = 0;
    HtmlTreeNode *last = furthest;
    HtmlTreeNode *node = furthest->open_parent;
    for (size_t inner = 1; node != formatting; inner++) {
      HtmlTreeNode *previous = node->open_parent;
      HtmlFormatting *node_entry = formatting_entry(tree, node);
      if (inner > 3 && node_entry) {
        remove_formatting(tree, node_entry);
        node_entry = NULL;
      }
      HtmlTreeNode **link = open_link(tree, node);
      if (!node_entry) {
        *link = previous;
        node = previous;
        continue;
      }
      HtmlTreeNode *clone = clone_element(tree, node);
      clone->open_parent = previous;
      *link = clone;
      node_entry->element = clone;
      if (!bookmark_moved) {
        bookmark = node_entry;
        bookmark_moved = 1;
      }
      insert_child(clone, last, NULL);
      last = clone;
      node = previous;
    }
    HtmlTreeNode *parent;
    HtmlTreeNode *before;
    insertion_location(tree, ancestor, &parent, &before);
    insert_child(parent, last, before);
    HtmlTreeNode *clone = clone_element(tree, formatting);
    while (furthest->node.first_child) {
      insert_child(clone, (HtmlTreeNode *)furthest->node.first_child, NULL);
    }
    insert_child(furthest, clone, NULL);
    remove_formatting(tree, entry);
    entry->element = clone;
    insert_formatting(tree, entry, bookmark);
    formatting_link = open_link(tree, formatting);
    *formatting_link = formatting->open_parent;
    HtmlTreeNode **furthest_link = open_link(tree, furthest);
    clone->open_parent = furthest;
    *furthest_link = clone;
  }
}

static size_t leading_space(const char *text) {
  size_t length = 0;
  while (html_space(text[length])) {
    length++;
  }
  return length;
}

static int heading(const char *name) {
  return ONE_OF(name, "h1", "h2", "h3", "h4", "h5", "h6");
}

#include "foreign.h"

static void body_start(HtmlTree *tree, HtmlToken token, HtmlTreeNode *table) {
  if (!strcmp(token.name, "image")) {
    token.name = "img";
  }
  const char *name = token.name;
  if (ONE_OF(name, "html", "body")) {
    if (tree->context || tree->templates) {
      return;
    }
    merge_attributes(!strcmp(name, "html") ? tree->html : tree->body, token.attributes);
    return;
  }
  if (ONE_OF(name, "caption", "col", "colgroup", "head", "tbody", "td", "tfoot", "th",
             "thead", "tr") ||
      (!strcmp(name, "form") && !tree->templates &&
       (tree->form || tree->context_form)) ||
      (!strcmp(name, "select") && tree->context &&
       !strcmp(tree->context->name, "select"))) {
    return;
  }
  if (ONE_OF(name, "li", "dd", "dt")) {
    close_list_item(tree, name);
  }
  if (paragraph_break(name) ||
      ONE_OF(name, "dd", "dt", "plaintext", "xmp", "listing")) {
    close_through(tree, find_open(tree, "p", 1));
  }
  if (heading(name) && heading(tree->open->node.name)) {
    close_through(tree, tree->open);
  } else if (ONE_OF(name, "rb", "rtc", "rp", "rt") && find_open(tree, "ruby", 0)) {
    implied_end_tags_except(tree, ONE_OF(name, "rp", "rt") ? "rtc" : NULL);
  } else if (!strcmp(name, "button")) {
    close_through(tree, find_open(tree, "button", 0));
  } else if (ONE_OF(name, "option", "optgroup", "hr")) {
    if (find_open(tree, "select", 0)) {
      implied_end_tags_except(tree, !strcmp(name, "option") ? "optgroup" : NULL);
    } else if (named(tree->open, "option") && strcmp(name, "hr")) {
      close_through(tree, tree->open);
    }
  } else if (ONE_OF(name, "input", "textarea", "select")) {
    HtmlTreeNode *select = find_open(tree, "select", 0);
    if (select) {
      close_through(tree, select);
      if (!strcmp(name, "select")) {
        return;
      }
    }
  }
  if (!strcmp(name, "a")) {
    HtmlFormatting *entry = find_formatting(tree, name);
    if (entry) {
      HtmlTreeNode *previous = entry->element;
      adopt_formatting(tree, name);
      entry = formatting_entry(tree, previous);
      if (entry) {
        remove_formatting(tree, entry);
      }
      HtmlTreeNode **link = open_link(tree, previous);
      if (*link) {
        *link = previous->open_parent;
      }
    }
  }
  if (!paragraph_break(name) &&
      !ONE_OF(name, "dd", "dt", "rb", "rtc", "rp", "rt", "listing", "base", "link",
              "meta", "title", "style", "script", "template", "textarea", "iframe",
              "noembed", "noframes", "plaintext")) {
    reconstruct_formatting(tree);
  }
  if (!strcmp(name, "nobr") && find_open(tree, name, 0)) {
    adopt_formatting(tree, name);
    reconstruct_formatting(tree);
  }
  HtmlTreeNode *before = NULL;
  HtmlTreeNode *parent = tree->open;
  if (table && table_children(tree, tree->open)) {
    insertion_location(tree, tree->open, &parent, &before);
  }
  if (ONE_OF(name, "svg", "math")) {
    foreign_element(tree, token, parent, before,
                    !strcmp(name, "svg") ? HTML_NS_SVG : HTML_NS_MATH);
    return;
  }
  if (head_element(tree, token, parent)) {
    return;
  }
  HtmlTreeNode *node = insert_element(tree, token, parent, before, !void_element(name));
  if (formatting_element(name)) {
    push_formatting(tree, node);
  } else if (formatting_boundary(name)) {
    push_formatting(tree, NULL);
  } else if ((tree->parser->scripting && !strcmp(name, "noscript")) ||
             ONE_OF(name, "textarea", "iframe", "xmp", "noembed", "noframes",
                    "plaintext")) {
    start_text_element(tree, node, named(node, "textarea"));
  } else if (ONE_OF(name, "pre", "listing")) {
    tree->ignore_line_feed = 1;
  } else if (named(node, "form") && !tree->templates) {
    tree->form = node;
  }
}

static void body_end(HtmlTree *tree, HtmlToken token) {
  const char *name = token.name;
  if (formatting_element(name)) {
    adopt_formatting(tree, name);
    return;
  }
  if (ONE_OF(name, "body", "html")) {
    if (tree->context || tree->templates) {
      return;
    }
    tree->mode = !strcmp(name, "html") ? AFTER_AFTER_BODY : AFTER_BODY;
    return;
  }
  if (!strcmp(name, "form")) {
    if (tree->templates) {
      HtmlTreeNode *node = find_open(tree, name, 0);
      if (node) {
        implied_end_tags_except(tree, NULL);
        close_through(tree, node);
      }
      return;
    }
    HtmlTreeNode *node = tree->form;
    tree->form = NULL;
    tree->context_form = NULL;
    if (node && in_scope(tree, node)) {
      implied_end_tags_except(tree, NULL);
      HtmlTreeNode **link = open_link(tree, node);
      *link = node->open_parent;
    }
    return;
  }
  if (heading(name)) {
    for (HtmlTreeNode *node = tree->open; node; node = node->open_parent) {
      if (heading(node->node.name)) {
        close_through(tree, node);
        break;
      }
      if (scope_boundary(node->node.name)) {
        break;
      }
    }
    return;
  }
  if (!strcmp(name, "br")) {
    body_start(tree, (HtmlToken){.type = HTML_TOKEN_START, .name = name},
               open_table(tree, 0));
    return;
  }
  if (!paragraph_break(name) && !ONE_OF(name, "dd", "dt", "button") &&
      !formatting_boundary(name)) {
    generic_end(tree, name);
    return;
  }
  HtmlTreeNode *node = find_open(tree, name, !strcmp(name, "p"));
  if (!node && !strcmp(name, "p")) {
    node = implied_element(tree, name, tree->open);
  }
  if (node && formatting_boundary(name)) {
    clear_closed_formatting(tree, node->open_parent);
  }
  close_through(tree, node);
}

static void body_token(HtmlTree *tree, HtmlToken token) {
  if (token_is(token, HTML_TOKEN_START, "template")) {
    start_template(tree, token, tree->open);
    return;
  }
  if ((tree->context && !strcmp(tree->context->name, "colgroup") &&
       tree->open == tree->html) ||
      (tree->templates && tree->templates->mode == TEMPLATE_COLUMNS &&
       tree->open == tree->templates->element)) {
    if (token.type == HTML_TOKEN_START && !strcmp(token.name, "col")) {
      insert_element(tree, token, tree->open, NULL, 0);
    } else if (token.type == HTML_TOKEN_TEXT) {
      size_t space = leading_space(token.data);
      append_text(tree, token.data, space, tree->open, NULL);
    }
    return;
  }
  if ((token.type == HTML_TOKEN_START &&
       ONE_OF(token.name, "caption", "col", "colgroup", "tbody", "td", "tfoot", "th",
              "thead", "tr")) ||
      token_is(token, HTML_TOKEN_END, "table")) {
    HtmlTreeNode *caption = find_open(tree, "caption", 0);
    if (caption) {
      clear_closed_formatting(tree, caption->open_parent);
      close_through(tree, caption);
    }
  }
  HtmlTreeNode *table = open_table(tree, 1);
  if (table_token(tree, token, table)) {
    return;
  }
  switch (token.type) {
  case HTML_TOKEN_TEXT: {
    size_t length = token.data_length;
    if (length && !(table && table_children(tree, tree->open) &&
                    leading_space(token.data) == length)) {
      reconstruct_formatting(tree);
    }
    HtmlTreeNode *before = NULL;
    HtmlTreeNode *parent = tree->open;
    if (table && table_children(tree, tree->open) &&
        leading_space(token.data) != length) {
      insertion_location(tree, tree->open, &parent, &before);
    }
    append_text(tree, token.data, length, parent, before);
    break;
  }
  case HTML_TOKEN_START:
    body_start(tree, token, open_table(tree, 0));
    break;
  case HTML_TOKEN_END:
    body_end(tree, token);
    break;
  case HTML_TOKEN_COMMENT:
  case HTML_TOKEN_PROCESSING_INSTRUCTION:
  case HTML_TOKEN_DOCTYPE:
  case HTML_TOKEN_EOF:
    break;
  }
}

static void template_token(HtmlTree *tree, HtmlToken token) {
  if (token.type == HTML_TOKEN_START &&
      ONE_OF(token.name, "base", "link", "meta", "noframes", "script", "style",
             "template", "title")) {
    head_element(tree, token, tree->open);
    return;
  }
  HtmlTemplate *state = tree->templates;
  if (state->mode == TEMPLATE_INITIAL) {
    if (token.type == HTML_TOKEN_END) {
      return;
    }
    if (token.type == HTML_TOKEN_START) {
      if (ONE_OF(token.name, "caption", "colgroup", "tbody", "tfoot", "thead")) {
        state->mode = TEMPLATE_TABLE;
      } else if (!strcmp(token.name, "col")) {
        state->mode = TEMPLATE_COLUMNS;
      } else if (!strcmp(token.name, "tr")) {
        state->mode = TEMPLATE_SECTION;
      } else if (ONE_OF(token.name, "td", "th")) {
        state->mode = TEMPLATE_ROW;
      } else {
        state->mode = TEMPLATE_BODY;
      }
    }
  }
  body_token(tree, token);
}

static void insert_token(HtmlTree *tree, HtmlToken token) {
  if (tree->ignore_line_feed) {
    tree->ignore_line_feed = 0;
    if (token.type == HTML_TOKEN_TEXT && *token.data == '\n') {
      token.data++;
      token.data_length--;
      if (!*token.data) {
        return;
      }
    }
  }
  if (tree->text_element) {
    if (token.type == HTML_TOKEN_TEXT) {
      append_text(tree, token.data, token.data_length, tree->text_element, NULL);
      return;
    }
    close_through(tree, tree->text_element);
    tree->text_element = NULL;
    if (token.type == HTML_TOKEN_END) {
      return;
    }
  }
  if (foreign_token(tree, token)) {
    return;
  }
  if (token_is(token, HTML_TOKEN_END, "template")) {
    close_template(tree);
    return;
  }
  if (token.type == HTML_TOKEN_COMMENT ||
      token.type == HTML_TOKEN_PROCESSING_INSTRUCTION) {
    HtmlTreeNode *parent = tree->open;
    if (tree->mode == AFTER_BODY) {
      parent = tree->html;
    } else if (tree->mode == AFTER_AFTER_BODY || tree->mode == AFTER_AFTER_FRAMESET) {
      parent = root(tree);
    }
    HtmlNodeType type =
        token.type == HTML_TOKEN_COMMENT ? HTML_COMMENT : HTML_PROCESSING_INSTRUCTION;
    new_node(tree, type, token, parent, NULL);
    return;
  }
  for (;;) {
    size_t space = token.type == HTML_TOKEN_TEXT ? leading_space(token.data) : 0;
    switch (tree->mode) {
    case INITIAL:
    case BEFORE_HTML:
    case BEFORE_HEAD:
      if (token.type == HTML_TOKEN_TEXT) {
        token.data += space;
        token.data_length -= space;
        if (!*token.data) {
          return;
        }
      }
      if (token.type == HTML_TOKEN_DOCTYPE) {
        if (tree->mode == INITIAL) {
          new_node(tree, HTML_DOCTYPE, token, root(tree), NULL);
          tree->mode = BEFORE_HTML;
        }
        return;
      }
      if (token.type == HTML_TOKEN_END &&
          !ONE_OF(token.name, "body", "head", "html", "br")) {
        return;
      }
      if (tree->mode != BEFORE_HEAD) {
        tree->mode = BEFORE_HEAD;
        if (token_is(token, HTML_TOKEN_START, "html")) {
          tree->html = insert_element(tree, token, root(tree), NULL, 1);
          return;
        }
        tree->html = implied_element(tree, "html", root(tree));
      } else {
        tree->mode = IN_HEAD;
        if (token_is(token, HTML_TOKEN_START, "head")) {
          tree->head = insert_element(tree, token, tree->html, NULL, 1);
          return;
        }
        if (token_is(token, HTML_TOKEN_START, "html")) {
          merge_attributes(tree->html, token.attributes);
          tree->mode = BEFORE_HEAD;
          return;
        }
        tree->head = implied_element(tree, "head", tree->html);
      }
      break;
    case IN_HEAD_NOSCRIPT:
      if (token.type == HTML_TOKEN_TEXT && space) {
        append_text(tree, token.data, space, tree->open, NULL);
        token.data += space;
        token.data_length -= space;
        if (!token.data_length) {
          return;
        }
      }
      if (token.type == HTML_TOKEN_DOCTYPE ||
          (token.type == HTML_TOKEN_START && ONE_OF(token.name, "head", "noscript")) ||
          (token.type == HTML_TOKEN_END && !ONE_OF(token.name, "noscript", "br"))) {
        return;
      }
      if (token_is(token, HTML_TOKEN_START, "html")) {
        merge_attributes(tree->html, token.attributes);
        return;
      }
      if (token.type == HTML_TOKEN_START &&
          ONE_OF(token.name, "basefont", "bgsound", "link", "meta", "noframes",
                 "style")) {
        head_element(tree, token, tree->open);
        return;
      }
      close_through(tree, tree->open);
      tree->mode = IN_HEAD;
      if (token_is(token, HTML_TOKEN_END, "noscript")) {
        return;
      }
      break;
    case IN_HEAD:
    case AFTER_HEAD:
      if (token.type == HTML_TOKEN_TEXT && space) {
        append_text(tree, token.data, space, tree->open, NULL);
        token.data += space;
        token.data_length -= space;
        if (!*token.data) {
          return;
        }
      }
      if (token.type == HTML_TOKEN_DOCTYPE ||
          token_is(token, HTML_TOKEN_START, "head")) {
        return;
      }
      if (token_is(token, HTML_TOKEN_START, "html")) {
        merge_attributes(tree->html, token.attributes);
        return;
      }
      if (tree->mode == IN_HEAD && token_is(token, HTML_TOKEN_START, "noscript")) {
        HtmlTreeNode *node = insert_element(tree, token, tree->head, NULL, 1);
        if (tree->parser->scripting) {
          start_text_element(tree, node, 0);
        } else {
          tree->mode = IN_HEAD_NOSCRIPT;
        }
        return;
      }
      if ((tree->mode == IN_HEAD || !token_is(token, HTML_TOKEN_START, "title")) &&
          head_element(tree, token, tree->head)) {
        return;
      }
      if (tree->mode == IN_HEAD) {
        if (token.type == HTML_TOKEN_END &&
            !ONE_OF(token.name, "body", "head", "html", "br")) {
          return;
        }
        close_through(tree, tree->head);
        tree->mode = AFTER_HEAD;
        if (token_is(token, HTML_TOKEN_END, "head")) {
          return;
        }
      } else {
        if (token.type == HTML_TOKEN_END && !ONE_OF(token.name, "body", "html", "br")) {
          return;
        }
        if (token_is(token, HTML_TOKEN_START, "frameset")) {
          tree->mode = IN_FRAMESET;
          insert_element(tree, token, tree->html, NULL, 1);
          return;
        }
        tree->mode = IN_BODY;
        if (token_is(token, HTML_TOKEN_START, "body")) {
          tree->body = insert_element(tree, token, tree->html, NULL, 1);
          return;
        }
        tree->body = implied_element(tree, "body", tree->html);
      }
      break;
    case IN_BODY:
      body_token(tree, token);
      return;
    case IN_TEMPLATE:
      if (token.type == HTML_TOKEN_EOF && tree->templates &&
          !(tree->context && tree->templates->element == tree->html)) {
        close_template(tree);
        break;
      }
      template_token(tree, token);
      return;
    case IN_FRAMESET:
    case AFTER_FRAMESET:
    case AFTER_AFTER_FRAMESET:
      if (token.type == HTML_TOKEN_TEXT) {
        for (size_t i = 0; i < token.data_length; ++i) {
          if (html_space(token.data[i])) {
            append_text(tree, token.data + i, 1, tree->open, NULL);
          }
        }
      } else if (token_is(token, HTML_TOKEN_START, "html")) {
        merge_attributes(tree->html, token.attributes);
      } else if (token_is(token, HTML_TOKEN_START, "noframes")) {
        head_element(tree, token, tree->open);
      } else if (tree->mode == IN_FRAMESET) {
        if (token_is(token, HTML_TOKEN_START, "frameset") ||
            token_is(token, HTML_TOKEN_START, "frame")) {
          insert_element(tree, token, tree->open, NULL,
                         !strcmp(token.name, "frameset"));
        } else if (token_is(token, HTML_TOKEN_END, "frameset") &&
                   tree->open != tree->html) {
          close_through(tree, tree->open);
          if (!tree->context && tree->open == tree->html) {
            tree->mode = AFTER_FRAMESET;
          }
        }
      } else if (token_is(token, HTML_TOKEN_END, "html")) {
        tree->mode = AFTER_AFTER_FRAMESET;
      }
      return;
    case AFTER_BODY:
    case AFTER_AFTER_BODY:
      if (token_is(token, HTML_TOKEN_END, "html")) {
        tree->mode = AFTER_AFTER_BODY;
        return;
      }
      if (token.type == HTML_TOKEN_EOF || token.type == HTML_TOKEN_DOCTYPE) {
        return;
      }
      if ((token.type == HTML_TOKEN_TEXT && !token.data[space]) ||
          token_is(token, HTML_TOKEN_START, "html")) {
        body_token(tree, token);
        return;
      }
      tree->mode = IN_BODY;
      break;
    }
  }
}

/* Finalize select controls after tree construction. Walking the finished
   tree also handles omitted end tags and nodes moved during error recovery.
   Templates are separate, disconnected documents. */
static const HtmlNode *next_descendant(const HtmlNode *parent, const HtmlNode *node,
                                       int descend) {
  if (descend && node->first_child) {
    return node->first_child;
  }
  while (node != parent && !node->next_sibling) {
    node = node->parent;
  }
  return node != parent ? node->next_sibling : NULL;
}

static int option_in_select(const HtmlNode *option, const HtmlNode *select,
                            int *disabled) {
  int group = 0;
  *disabled = html_element_attribute(option, "disabled") != NULL;
  for (const HtmlNode *node = option->parent; node != select; node = node->parent) {
    if (ONE_OF(node->name, "datalist", "hr", "option", "selectedcontent", "select")) {
      return 0;
    }
    if (ONE_OF(node->name, "optgroup")) {
      if (group) {
        return 0;
      }
      group = 1;
      *disabled |= html_element_attribute(node, "disabled") != NULL;
    }
  }
  return 1;
}

static int single_row(const HtmlNode *select) {
  const char *size = html_element_attribute(select, "size");
  if (!size) {
    return 1;
  }
  while (html_space(*size)) {
    size++;
  }
  if (*size == '+') {
    size++;
  }
  while (*size == '0') {
    size++;
  }
  return *size < '1' || *size > '9' ||
         (*size == '1' && (size[1] < '0' || size[1] > '9'));
}

/* The document owns immutable text and attributes. A clone needs its own node
   and links, including an independent fragment for any nested template. */
static HtmlTreeNode *copy_node(HtmlTree *tree, HtmlTreeNode *target,
                               const HtmlNode *source) {
  HtmlTreeNode *copy = html_allocate(tree->parser, sizeof *copy);
  *copy = (HtmlTreeNode){.node = *source};
  copy->node.parent = NULL;
  copy->node.first_child = NULL;
  copy->node.next_sibling = NULL;
  copy->node.template_content = NULL;
  insert_child(target, copy, NULL);
  return copy;
}

static void copy_option_children(HtmlTree *tree, HtmlTreeNode *target,
                                 const HtmlNode *option) {
  typedef struct CopyFrame {
    const HtmlNode *next;
    HtmlTreeNode *parent;
    struct CopyFrame *previous;
  } CopyFrame;

  CopyFrame initial = {.next = option->first_child, .parent = target};
  CopyFrame *frame = &initial;
  while (frame) {
    const HtmlNode *child = frame->next;
    if (!child) {
      frame = frame->previous;
      continue;
    }
    frame->next = child->next_sibling;
    if (frame == &initial && child->type == HTML_ELEMENT &&
        ONE_OF(child->name, "script", "frame", "iframe", "embed", "object")) {
      continue;
    }
    HtmlTreeNode *copy = copy_node(tree, frame->parent, child);
    if (child->template_content) {
      HtmlTreeNode *fragment = html_allocate(tree->parser, sizeof *fragment);
      *fragment = (HtmlTreeNode){.node = {.type = HTML_DOCUMENT_FRAGMENT}};
      copy->node.template_content = &fragment->node;
      child = child->template_content;
      copy = fragment;
    }
    if (child->first_child) {
      CopyFrame *nested = html_allocate(tree->parser, sizeof *nested);
      *nested =
          (CopyFrame){.next = child->first_child, .parent = copy, .previous = frame};
      frame = nested;
    }
  }
}

static void fill_selected_content(HtmlTree *tree, const HtmlNode *select,
                                  HtmlTreeNode *target) {
  target->node.first_child = NULL;
  target->last_child = NULL;
  int multiple = html_element_attribute(select, "multiple") != NULL;
  const HtmlNode *selected = NULL;
  const HtmlNode *first_enabled = NULL;
  for (const HtmlNode *node = select->first_child; node;
       node = next_descendant(
           select, node,
           !ONE_OF(node->name, "selectedcontent", "option", "datalist", "select"))) {
    int disabled;
    if (node->type != HTML_ELEMENT || !ONE_OF(node->name, "option") ||
        !option_in_select(node, select, &disabled)) {
      continue;
    }
    if (multiple) {
      copy_option_children(tree, copy_node(tree, target, node), node);
    } else if (html_element_attribute(node, "selected")) {
      selected = node;
    } else if (!first_enabled && !disabled) {
      first_enabled = node;
    }
  }
  if (!multiple) {
    if (!selected && single_row(select)) {
      selected = first_enabled;
    }
    if (selected) {
      copy_option_children(tree, target, selected);
    }
  }
}

/* Option values default to the descendant text outside scripts, with ASCII
   whitespace collapsed. Preserve the original text nodes for serialization. */
static void prepare_options(HtmlParser *parser, const HtmlNode *root_node) {
  for (const HtmlNode *node = root_node->first_child; node;
       node = next_descendant(root_node, node, 1)) {
    if (node->type != HTML_ELEMENT || strcmp(node->name, "option") ||
        html_element_attribute(node, "value")) {
      continue;
    }
    parser->buffer_length = 0;
    int space = 0;
    for (const HtmlNode *child = node->first_child; child;
         child = next_descendant(node, child, !ONE_OF(child->name, "script"))) {
      if (child->type != HTML_TEXT) {
        continue;
      }
      for (size_t i = 0; i < child->data_length; ++i) {
        unsigned char byte = child->data[i];
        if (html_space(byte)) {
          space = parser->buffer_length != 0;
        } else {
          if (space) {
            html_append_byte(parser, ' ');
          }
          html_append_byte(parser, byte);
          space = 0;
        }
      }
    }
    ((HtmlNode *)node)->option_text =
        html_copy(parser, parser->buffer, parser->buffer_length);
  }
}

static void finalize_selects(HtmlTree *tree) {
  const HtmlNode *document = &root(tree)->node;
  for (const HtmlNode *node = document->first_child; node;
       node = next_descendant(document, node,
                              !ONE_OF(node->name, "selectedcontent", "option"))) {
    if (node->type != HTML_ELEMENT || !ONE_OF(node->name, "selectedcontent")) {
      continue;
    }
    const HtmlNode *select = NULL;
    for (const HtmlNode *ancestor = node->parent; ancestor;
         ancestor = ancestor->parent) {
      if (ONE_OF(ancestor->name, "select")) {
        if (select) {
          select = NULL;
          break;
        }
        select = ancestor;
      }
    }
    if (select) {
      fill_selected_content(tree, select, (HtmlTreeNode *)node);
    }
  }
}

static int parse_document(HtmlDocument *document, const HtmlNode *context,
                          const char *bytes, size_t length, int scripting) {
  HtmlParser parser = {
      .document = document, .fragment = context != NULL, .scripting = scripting};
  if (setjmp(parser.allocation_failure)) {
    return 0;
  }
  HtmlTree tree = {.parser = &parser, .open = &document->root, .context = context};
  if (context) {
    document->root.node.type = HTML_DOCUMENT_FRAGMENT;
    tree.html = implied_element(&tree, "html", &document->root);
    tree.head = tree.body = tree.html;
    tree.mode = !strcmp(context->name, "html") ? BEFORE_HEAD : IN_BODY;
    if (!strcmp(context->name, "template")) {
      HtmlTemplate *state = html_allocate(&parser, sizeof *state);
      *state = (HtmlTemplate){.element = tree.html, .return_mode = IN_BODY};
      tree.templates = state;
      tree.mode = IN_TEMPLATE;
    }
    for (const HtmlNode *node = context; node; node = node->parent) {
      if (node->type == HTML_ELEMENT && !strcmp(node->name, "form")) {
        tree.context_form = node;
        break;
      }
    }
    if ((scripting && !strcmp(context->name, "noscript")) ||
        ONE_OF(context->name, "title", "textarea", "style", "xmp", "iframe", "noembed",
               "noframes", "script", "plaintext")) {
      parser.text_element = context->name;
      parser.text_references = ONE_OF(context->name, "title", "textarea");
      parser.text_fragment = 1;
    }
  }
  html_preprocess(&parser, bytes, length);
  HtmlToken token;
  do {
    parser.foreign = adjusted_current(&tree)->ns != HTML_NS_HTML;
    token = html_next_token(&parser);
    insert_token(&tree, token);
  } while (token.type != HTML_TOKEN_EOF);
  prepare_options(&parser, &document->root.node);
  if (!context) {
    finalize_selects(&tree);
  } else {
    document->root.node.first_child = tree.html->node.first_child;
    document->root.last_child = tree.html->last_child;
    for (const HtmlNode *node = document->root.node.first_child; node;
         node = node->next_sibling) {
      ((HtmlNode *)node)->parent = &document->root.node;
    }
  }
  return 1;
}

HtmlDocument *html_parse_markup(const HtmlNode *context, const char *bytes,
                                size_t length, int scripting) {
  if (context && (context->type != HTML_ELEMENT || !context->name)) {
    return NULL;
  }
  HtmlDocument *document = calloc(1, sizeof *document);
  if (document && !parse_document(document, context, bytes, length, scripting)) {
    html_document_free(document);
    return NULL;
  }
  return document;
}

HtmlDocument *html_document_parse(const char *bytes, size_t length) {
  return html_parse_markup(NULL, bytes, length, 0);
}

HtmlDocument *html_fragment_parse(const HtmlNode *context, const char *bytes,
                                  size_t length) {
  return context ? html_parse_markup(context, bytes, length, 0) : NULL;
}

typedef struct {
  char *bytes;
  size_t length;
  size_t capacity;
  int failed;
} HtmlSerialization;

static void serialize_bytes(HtmlSerialization *output, const char *bytes,
                            size_t length) {
  if (output->failed || length >= SIZE_MAX - output->length) {
    output->failed = 1;
    return;
  }
  size_t needed = output->length + length + 1;
  if (needed > output->capacity) {
    size_t capacity = needed > SIZE_MAX / 2 ? needed : needed * 2;
    char *next = realloc(output->bytes, capacity);
    if (!next) {
      output->failed = 1;
      return;
    }
    output->bytes = next;
    output->capacity = capacity;
  }
  if (length) {
    memcpy(output->bytes + output->length, bytes, length);
  }
  output->length += length;
  output->bytes[output->length] = 0;
}

static void serialize_string(HtmlSerialization *output, const char *text) {
  serialize_bytes(output, text, strlen(text));
}

static void serialize_escaped(HtmlSerialization *output, const char *bytes,
                              size_t length, int attribute) {
  if (!length) {
    return;
  }
  size_t start = 0;
  for (size_t i = 0; i < length; i++) {
    const char *replacement = NULL;
    size_t consumed = 1;
    switch ((unsigned char)bytes[i]) {
    case '&':
      replacement = "&amp;";
      break;
    case '<':
      replacement = "&lt;";
      break;
    case '>':
      replacement = "&gt;";
      break;
    case '"':
      replacement = attribute ? "&quot;" : NULL;
      break;
    case 0xc2:
      if (i + 1 < length && (unsigned char)bytes[i + 1] == 0xa0) {
        replacement = "&nbsp;";
        consumed = 2;
      }
      break;
    }
    if (replacement) {
      serialize_bytes(output, bytes + start, i - start);
      serialize_string(output, replacement);
      i += consumed - 1;
      start = i + 1;
    }
  }
  serialize_bytes(output, bytes + start, length - start);
}

static void serialize_start(HtmlSerialization *output, const HtmlNode *node) {
  switch (node->type) {
  case HTML_ELEMENT:
    serialize_string(output, "<");
    serialize_string(output, node->name);
    for (const HtmlAttribute *attribute = node->attributes; attribute;
         attribute = attribute->next) {
      serialize_string(output, " ");
      serialize_string(output, attribute->name);
      serialize_string(output, "=\"");
      serialize_escaped(output, attribute->value, strlen(attribute->value), 1);
      serialize_string(output, "\"");
    }
    serialize_string(output, ">");
    break;
  case HTML_TEXT:
    if (node->parent && !node->parent->ns && node->parent->type == HTML_ELEMENT &&
        ONE_OF(node->parent->name, "style", "script", "xmp", "iframe", "noembed",
               "noframes", "plaintext")) {
      serialize_bytes(output, node->data, node->data_length);
    } else {
      serialize_escaped(output, node->data, node->data_length, 0);
    }
    break;
  case HTML_COMMENT:
    serialize_string(output, "<!--");
    serialize_bytes(output, node->data, node->data_length);
    serialize_string(output, "-->");
    break;
  case HTML_PROCESSING_INSTRUCTION:
    serialize_string(output, "<?");
    serialize_string(output, node->name);
    serialize_string(output, " ");
    serialize_bytes(output, node->data, node->data_length);
    serialize_string(output, "?>");
    break;
  case HTML_DOCTYPE:
    serialize_string(output, "<!DOCTYPE ");
    serialize_string(output, node->name);
    serialize_string(output, ">");
    break;
  case HTML_DOCUMENT:
  case HTML_DOCUMENT_FRAGMENT:
    break;
  }
}

static void serialize_end(HtmlSerialization *output, const HtmlNode *node) {
  if (node->type == HTML_ELEMENT && (node->ns || !void_element(node->name))) {
    serialize_string(output, "</");
    serialize_string(output, node->name);
    serialize_string(output, ">");
  }
}

static const HtmlNode *serialized_children(const HtmlNode *node) {
  if (node->type == HTML_ELEMENT && !node->ns && void_element(node->name)) {
    return NULL;
  }
  return node->template_content ? node->template_content->first_child
                                : node->first_child;
}

char *html_serialize_children(const HtmlNode *parent, size_t *length) {
  if (length) {
    *length = 0;
  }
  if (!parent) {
    return NULL;
  }
  HtmlSerialization output = {0};
  serialize_string(&output, "");

  /* Template fragments have no DOM parent. Keep traversal continuations here
   * rather than manufacturing parent links or recursing through nested content. */
  typedef struct {
    const HtmlNode *element;
    const HtmlNode *next;
  } Frame;

  Frame *stack = NULL;
  size_t count = 0;
  size_t capacity = 0;
  const HtmlNode *node = serialized_children(parent);
  while ((node || count) && !output.failed) {
    if (!node) {
      Frame frame = stack[--count];
      serialize_end(&output, frame.element);
      node = frame.next;
      continue;
    }
    serialize_start(&output, node);
    const HtmlNode *children = serialized_children(node);
    if (children) {
      if (count == capacity) {
        if (capacity > SIZE_MAX / 2 / sizeof *stack) {
          output.failed = 1;
          break;
        }
        size_t next_capacity = capacity ? capacity * 2 : 16;
        Frame *next = realloc(stack, next_capacity * sizeof *next);
        if (!next) {
          output.failed = 1;
          break;
        }
        stack = next;
        capacity = next_capacity;
      }
      stack[count++] = (Frame){.element = node, .next = node->next_sibling};
      node = children;
      continue;
    }
    serialize_end(&output, node);
    node = node->next_sibling;
  }
  free(stack);
  if (output.failed) {
    free(output.bytes);
    return NULL;
  }
  if (length) {
    *length = output.length;
  }
  return output.bytes;
}
