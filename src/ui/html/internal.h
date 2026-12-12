#ifndef ZIRAN_HTML_INTERNAL_H
#define ZIRAN_HTML_INTERNAL_H

#include "document.h"
#include <setjmp.h>

typedef struct HtmlBlock HtmlBlock;

typedef struct HtmlTreeNode {
  HtmlNode node;
  struct HtmlTreeNode *last_child;
  struct HtmlTreeNode *previous_sibling;
  struct HtmlTreeNode *open_parent;
  int inside_foreign;
  size_t text_capacity;
} HtmlTreeNode;

struct HtmlDocument {
  HtmlBlock *storage;
  HtmlTreeNode root;
};

typedef enum {
  HTML_TOKEN_EOF,
  HTML_TOKEN_DOCTYPE,
  HTML_TOKEN_START,
  HTML_TOKEN_END,
  HTML_TOKEN_TEXT,
  HTML_TOKEN_COMMENT,
  HTML_TOKEN_PROCESSING_INSTRUCTION
} HtmlTokenType;

typedef struct {
  HtmlTokenType type;
  const char *name;
  /* DOCTYPE identifiers are null when omitted and may be explicitly empty. */
  const char *public_id;
  const char *system_id;
  const char *data;
  size_t data_length;
  HtmlAttribute *attributes;
  int self_closing;
} HtmlToken;

typedef struct {
  HtmlDocument *document;
  jmp_buf allocation_failure;
  const char *input;
  size_t length;
  size_t cursor;
  char *buffer;
  size_t buffer_length;
  size_t buffer_capacity;
  const char *text_element;
  int text_references;
  int text_fragment;
  int scripting;
  int fragment;
  int foreign;
} HtmlParser;

HtmlDocument *html_parse_markup(const HtmlNode *context, const char *bytes,
                                size_t length, int scripting);
void *html_allocate(HtmlParser *parser, size_t size);
unsigned short html_windows_1252(unsigned char byte);
char *html_url_normalize(const char *text);
char *html_copy(HtmlParser *parser, const char *text, size_t length);
int html_space(unsigned char byte);
unsigned char html_ascii_lower(unsigned char byte);
int html_ascii_equal(const char *left, const char *right);
void html_append_byte(HtmlParser *parser, unsigned char byte);
void html_append_codepoint(HtmlParser *parser, unsigned long codepoint);
void html_read_reference(HtmlParser *parser, int in_attribute);
void html_preprocess(HtmlParser *parser, const char *bytes, size_t length);
void html_prepare_attributes(HtmlParser *, const char *, HtmlAttribute *);
const char *html_reflection_attribute(const HtmlNode *, const char *, int *boolean);
HtmlToken html_next_token(HtmlParser *parser);

#endif
