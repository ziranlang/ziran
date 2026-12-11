#include "internal.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
  INITIAL,
  BEFORE_HTML,
  BEFORE_HEAD,
  IN_HEAD,
  AFTER_HEAD,
  IN_BODY,
  AFTER_BODY,
  AFTER_AFTER_BODY
} HtmlInsertionMode;

typedef struct {
  HtmlParser *parser;
  HtmlTreeNode *open;
  HtmlTreeNode *html;
  HtmlTreeNode *head;
  HtmlTreeNode *body;
  HtmlTreeNode *form;
  HtmlTreeNode *text_element;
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

static void insert_child(HtmlTreeNode *parent, HtmlTreeNode *child,
                         HtmlTreeNode *before) {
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
  return ONE_OF(name, "area", "base", "br", "col", "embed", "hr", "img", "input",
                "link", "meta", "source", "track", "wbr");
}

static int paragraph_break(const char *name) {
  return ONE_OF(name, "address", "article", "aside", "blockquote", "details", "dialog",
                "div", "dl", "fieldset", "figcaption", "figure", "footer", "form", "h1",
                "h2", "h3", "h4", "h5", "h6", "header", "hgroup", "hr", "li", "main",
                "menu", "nav", "ol", "p", "pre", "search", "section", "summary",
                "table", "ul");
}

static int scope_boundary(const char *name) {
  return ONE_OF(name, "caption", "html", "table", "td", "th", "object", "template");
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
  if (node) {
    tree->open = node->open_parent;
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
  tree->ignore_line_feed = named(node, "textarea");
}

static int head_element(HtmlTree *tree, HtmlToken token, HtmlTreeNode *parent) {
  if (token.type != HTML_TOKEN_START) {
    return 0;
  }
  if (ONE_OF(token.name, "base", "link", "meta")) {
    insert_element(tree, token, parent, NULL, 0);
    return 1;
  }
  if (ONE_OF(token.name, "title", "style", "script")) {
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
    if (named(node, "template") || named(node, "caption") ||
        (!within_cell && ONE_OF(node->node.name, "td", "th"))) {
      break;
    }
  }
  return NULL;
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
        close_through(tree, node);
        break;
      }
    }
    return 1;
  }
  if (cell || row || section || ONE_OF(name, "caption", "col", "colgroup")) {
    HtmlTreeNode *target = table;
    for (HtmlTreeNode *node = tree->open; node != table; node = node->open_parent) {
      if ((cell && named(node, "tr")) ||
          ((cell || row) && table_section(node->node.name)) ||
          (!strcmp(name, "col") && named(node, "colgroup"))) {
        target = node;
        break;
      }
    }
    tree->open = target;
    if ((cell || row) && tree->open == table) {
      implied_element(tree, "tbody", tree->open);
    }
    if (cell && !named(tree->open, "tr")) {
      implied_element(tree, "tr", tree->open);
    }
    if (!strcmp(name, "col") && !named(tree->open, "colgroup")) {
      implied_element(tree, "colgroup", tree->open);
    }
    insert_element(tree, token, tree->open, NULL, !void_element(name));
    return 1;
  }
  return 0;
}

static int table_children(const HtmlTreeNode *node) {
  return ONE_OF(node->node.name, "table", "colgroup", "tbody", "tfoot", "thead", "tr");
}

static size_t leading_space(const char *text) {
  size_t length = 0;
  while (html_space(text[length])) {
    length++;
  }
  return length;
}

static void body_start(HtmlTree *tree, HtmlToken token, HtmlTreeNode *table) {
  const char *name = token.name;
  if (ONE_OF(name, "html", "body")) {
    merge_attributes(!strcmp(name, "html") ? tree->html : tree->body, token.attributes);
    return;
  }
  if (ONE_OF(name, "caption", "col", "colgroup", "head", "tbody", "td", "tfoot", "th",
             "thead", "tr") ||
      (!strcmp(name, "form") && tree->form)) {
    return;
  }
  if (ONE_OF(name, "li", "dd", "dt")) {
    close_list_item(tree, name);
  }
  if (paragraph_break(name) || ONE_OF(name, "dd", "dt")) {
    close_through(tree, find_open(tree, "p", 1));
  }
  if (!strcmp(name, "button")) {
    close_through(tree, find_open(tree, "button", 0));
  } else if (ONE_OF(name, "option", "optgroup", "hr")) {
    if (named(tree->open, "option")) {
      close_through(tree, tree->open);
    }
    if (named(tree->open, "optgroup") && strcmp(name, "option")) {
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
  HtmlTreeNode *before = table && table_children(tree->open) ? table : NULL;
  HtmlTreeNode *parent = before ? (HtmlTreeNode *)table->node.parent : tree->open;
  if (head_element(tree, token, parent)) {
    return;
  }
  HtmlTreeNode *node = insert_element(tree, token, parent, before, !void_element(name));
  if (ONE_OF(name, "textarea", "iframe")) {
    start_text_element(tree, node, named(node, "textarea"));
  } else if (named(node, "pre")) {
    tree->ignore_line_feed = 1;
  } else if (named(node, "form")) {
    tree->form = node;
  }
}

static void body_end(HtmlTree *tree, HtmlToken token) {
  const char *name = token.name;
  if (ONE_OF(name, "body", "html")) {
    tree->mode = !strcmp(name, "html") ? AFTER_AFTER_BODY : AFTER_BODY;
    return;
  }
  if (!strcmp(name, "form")) {
    HtmlTreeNode **link = &tree->open;
    while (*link && *link != tree->form) {
      link = &(*link)->open_parent;
    }
    if (*link) {
      *link = (*link)->open_parent;
    }
    tree->form = NULL;
    return;
  }
  if (!strcmp(name, "br")) {
    insert_element(tree, (HtmlToken){.name = name}, tree->open, NULL, 0);
    return;
  }
  HtmlTreeNode *node = find_open(tree, name, !strcmp(name, "p"));
  if (!node && !strcmp(name, "p")) {
    node = implied_element(tree, name, tree->open);
  }
  close_through(tree, node);
}

static void body_token(HtmlTree *tree, HtmlToken token) {
  HtmlTreeNode *table = open_table(tree, 1);
  if (table_token(tree, token, table)) {
    return;
  }
  switch (token.type) {
  case HTML_TOKEN_TEXT: {
    size_t length = token.data_length;
    HtmlTreeNode *before =
        table && table_children(tree->open) && leading_space(token.data) != length
            ? table
            : NULL;
    HtmlTreeNode *parent = before ? (HtmlTreeNode *)table->node.parent : tree->open;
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
  if (token.type == HTML_TOKEN_COMMENT ||
      token.type == HTML_TOKEN_PROCESSING_INSTRUCTION) {
    HtmlTreeNode *parent = tree->open;
    if (tree->mode == AFTER_BODY) {
      parent = tree->html;
    } else if (tree->mode == AFTER_AFTER_BODY) {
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

static int parse_document(HtmlDocument *document, const char *bytes, size_t length) {
  HtmlParser parser = {.document = document};
  if (setjmp(parser.allocation_failure)) {
    return 0;
  }
  HtmlTree tree = {.parser = &parser, .open = &document->root};
  html_preprocess(&parser, bytes, length);
  HtmlToken token;
  do {
    token = html_next_token(&parser);
    insert_token(&tree, token);
  } while (token.type != HTML_TOKEN_EOF);
  return 1;
}

HtmlDocument *html_document_parse(const char *bytes, size_t length) {
  HtmlDocument *document = calloc(1, sizeof *document);
  if (document && !parse_document(document, bytes, length)) {
    html_document_free(document);
    return NULL;
  }
  return document;
}
