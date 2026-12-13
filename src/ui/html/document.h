#ifndef ZIRAN_HTML_DOCUMENT_H
#define ZIRAN_HTML_DOCUMENT_H

#include <stddef.h>

typedef enum {
  HTML_DOCUMENT,
  HTML_DOCTYPE,
  HTML_ELEMENT,
  HTML_TEXT,
  HTML_COMMENT,
  HTML_PROCESSING_INSTRUCTION,
  HTML_DOCUMENT_FRAGMENT
} HtmlNodeType;

typedef struct HtmlAttribute {
  const char *name;
  const char *value;
  const struct HtmlAttribute *next;
  /* Normalized getter spelling, separate from the original content attribute. */
  const char *reflected;
} HtmlAttribute;

typedef enum { HTML_NS_HTML, HTML_NS_SVG, HTML_NS_MATH } HtmlNamespace;

typedef struct HtmlNode {
  HtmlNodeType type;
  const char *name;
  /* DOCTYPE identifiers are null when omitted and may be explicitly empty. */
  const char *public_id;
  const char *system_id;
  const char *data;
  size_t data_length;
  const HtmlAttribute *attributes;
  const struct HtmlNode *parent;
  const struct HtmlNode *first_child;
  const struct HtmlNode *next_sibling;
  /* A template's detached content fragment; null for all other nodes. */
  const struct HtmlNode *template_content;
  /* The whitespace-normalized text of an option without a value attribute. */
  const char *option_text;
  HtmlNamespace ns;
} HtmlNode;

typedef struct HtmlDocument HtmlDocument;

/* Decode one semicolon-terminated character reference starting after '&'.
 * Return the number of consumed bytes or zero. At most two Unicode scalars
 * are written as UTF-8 into the caller's eight-byte buffer. */
size_t html_terminated_reference(const char *input, size_t length, char output[8],
                                 size_t *written);

/* Parse a complete UTF-8 document with scripting disabled. The document owns all
   node, attribute and string storage. A null result means allocation failed. */
HtmlDocument *html_document_parse(const char *bytes, size_t length);
/* Parse children for an HTML context element. Its ancestor chain supplies the
   form context; it is read only and need not belong to this document. Scripting
   is disabled. The result owns its nodes, without retaining the context. */
HtmlDocument *html_fragment_parse(const HtmlNode *context, const char *bytes,
                                  size_t length);
/* Serialize a node's children as HTML with scripting disabled. Templates use
   their content fragment. The returned UTF-8 string is allocated with malloc;
   the caller frees it. */
char *html_serialize_children(const HtmlNode *node, size_t *length);
const HtmlNode *html_document_root(const HtmlDocument *document);
void html_document_free(HtmlDocument *document);
const char *html_element_attribute(const HtmlNode *node, const char *name);

/* Classify an HTML handler declaration without compiling or enabling scripts.
   WINDOW denotes a slot reflected by body/frameset when the document is active.
   The event type is borrowed from the document or static storage. */
typedef enum {
  HTML_NO_HANDLER,
  HTML_ELEMENT_HANDLER,
  HTML_WINDOW_HANDLER
} HtmlHandlerTarget;

typedef struct {
  HtmlHandlerTarget target;
  const char *event_type;
} HtmlHandler;

HtmlHandler html_event_handler(const HtmlNode *node, const HtmlAttribute *attribute);

/* Read a reflected IDL property from the initial, immutable HTML tree. Property
   names are case-sensitive. Unsupported properties are distinct from a known
   nullable property. Strings are borrowed from the document or static storage. */
typedef enum {
  HTML_PROPERTY_UNKNOWN,
  HTML_PROPERTY_NULL,
  HTML_PROPERTY_STRING,
  HTML_PROPERTY_BOOLEAN,
  HTML_PROPERTY_INTEGER
} HtmlPropertyType;

typedef struct {
  HtmlPropertyType type;
  const char *text;
  long number;
} HtmlProperty;

HtmlProperty html_reflected_property(const HtmlNode *node, const char *property);

#endif
