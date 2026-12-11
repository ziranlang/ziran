#include "driver.h"
#include "../ui/html/document.h"
#include <string.h>

static void bytes(const char *text, size_t length) {
  putchar('"');
  for (size_t i = 0; i < length; i++) {
    unsigned char byte = text[i];
    if (byte == '"' || byte == '\\') {
      putchar('\\');
      putchar(byte);
    } else if (byte < 0x20) {
      printf("\\u%04x", (unsigned)byte);
    } else {
      putchar(byte);
    }
  }
  putchar('"');
}

static void string(const char *text) {
  bytes(text, strlen(text));
}

static void begin_node(const HtmlNode *node) {
  static const char *const types[] = {"document", "doctype", "element",
                                      "text",     "comment", "processing-instruction"};
  fputs("{\"type\":", stdout);
  string(types[node->type]);
  if (node->name) {
    fputs(",\"name\":", stdout);
    string(node->name);
  }
  if (node->data) {
    fputs(",\"data\":", stdout);
    bytes(node->data, node->data_length);
  }
  if (node->type == HTML_ELEMENT) {
    fputs(",\"attributes\":{", stdout);
    for (const HtmlAttribute *attribute = node->attributes; attribute;
         attribute = attribute->next) {
      string(attribute->name);
      putchar(':');
      string(attribute->value);
      if (attribute->next) {
        putchar(',');
      }
    }
    putchar('}');
  }
  fputs(",\"children\":[", stdout);
}

void driver_inspect_html(const char *bytes, size_t size) {
  HtmlDocument *document = html_document_parse(bytes, size);
  if (!document) {
    zx_error("cannot allocate HTML document");
  }
  const HtmlNode *root = html_document_root(document);
  const HtmlNode *node = root;
  for (;;) {
    begin_node(node);
    if (node->first_child) {
      node = node->first_child;
      continue;
    }
    fputs("]}", stdout);
    while (node != root && !node->next_sibling) {
      node = node->parent;
      fputs("]}", stdout);
    }
    if (node == root) {
      break;
    }
    putchar(',');
    node = node->next_sibling;
  }
  putchar('\n');
  html_document_free(document);
  if (fflush(stdout) || ferror(stdout)) {
    zx_error("cannot write HTML document tree");
  }
}
