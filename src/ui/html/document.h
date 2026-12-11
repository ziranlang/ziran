#ifndef ZIRAN_HTML_DOCUMENT_H
#define ZIRAN_HTML_DOCUMENT_H

#include <stddef.h>

typedef enum {
  HTML_DOCUMENT,
  HTML_DOCTYPE,
  HTML_ELEMENT,
  HTML_TEXT,
  HTML_COMMENT,
  HTML_PROCESSING_INSTRUCTION
} HtmlNodeType;

typedef struct HtmlAttribute {
  const char *name;
  const char *value;
  const struct HtmlAttribute *next;
} HtmlAttribute;

typedef struct HtmlNode {
  HtmlNodeType type;
  const char *name;
  const char *data;
  size_t data_length;
  const HtmlAttribute *attributes;
  const struct HtmlNode *parent;
  const struct HtmlNode *first_child;
  const struct HtmlNode *next_sibling;
} HtmlNode;

typedef struct HtmlDocument HtmlDocument;

/* Parse a complete UTF-8 document with scripting disabled. The document owns all
   node, attribute and string storage. A null result means allocation failed. */
HtmlDocument *html_document_parse(const char *bytes, size_t length);
const HtmlNode *html_document_root(const HtmlDocument *document);
void html_document_free(HtmlDocument *document);
const char *html_element_attribute(const HtmlNode *node, const char *name);

#endif
