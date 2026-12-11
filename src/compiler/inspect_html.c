#include "driver.h"
#include "../ui/html/document.h"
#include <stdint.h>
#include <stdlib.h>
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

static void handlers(const HtmlNode *node) {
  int opened = 0;
  for (const HtmlAttribute *attribute = node->attributes; attribute;
       attribute = attribute->next) {
    HtmlHandler handler = html_event_handler(node, attribute);
    if (handler.target == HTML_NO_HANDLER) {
      continue;
    }
    fputs(opened ? "," : ",\"eventHandlers\":{", stdout);
    opened = 1;
    string(attribute->name);
    fputs(":{\"type\":", stdout);
    string(handler.event_type);
    fputs(",\"target\":", stdout);
    string(handler.target == HTML_WINDOW_HANDLER ? "window" : "element");
    putchar('}');
  }
  if (opened) {
    putchar('}');
  }
}

static void begin_node(const HtmlNode *node) {
  static const char *const types[] = {"document",         "doctype",
                                      "element",          "text",
                                      "comment",          "processing-instruction",
                                      "document-fragment"};
  fputs("{\"type\":", stdout);
  string(types[node->type]);
  if (node->name) {
    fputs(",\"name\":", stdout);
    string(node->name);
  }
  if (node->public_id) {
    fputs(",\"publicId\":", stdout);
    string(node->public_id);
  }
  if (node->system_id) {
    fputs(",\"systemId\":", stdout);
    string(node->system_id);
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
    handlers(node);
  }
  fputs(",\"children\":[", stdout);
}

typedef struct {
  const HtmlNode *node;
  const HtmlNode *next_child;
  int children_done;
} HtmlInspectFrame;

static void push_node(HtmlInspectFrame **stack, size_t *count, size_t *capacity,
                      const HtmlNode *node) {
  if (*count == *capacity) {
    if (*capacity > SIZE_MAX / 2 / sizeof **stack) {
      zx_error("HTML document tree is too large");
    }
    size_t next_capacity = *capacity ? *capacity * 2 : 16;
    HtmlInspectFrame *next = realloc(*stack, next_capacity * sizeof *next);
    if (!next) {
      zx_error("cannot allocate HTML document traversal");
    }
    *stack = next;
    *capacity = next_capacity;
  }
  (*stack)[(*count)++] =
      (HtmlInspectFrame){.node = node, .next_child = node->first_child};
  begin_node(node);
}

void driver_inspect_html(const char *bytes, size_t size) {
  HtmlDocument *document = html_document_parse(bytes, size);
  if (!document) {
    zx_error("cannot allocate HTML document");
  }
  HtmlInspectFrame *stack = NULL;
  size_t count = 0;
  size_t capacity = 0;
  push_node(&stack, &count, &capacity, html_document_root(document));
  while (count) {
    HtmlInspectFrame *frame = &stack[count - 1];
    if (!frame->children_done && frame->next_child) {
      const HtmlNode *child = frame->next_child;
      if (child != frame->node->first_child) {
        putchar(',');
      }
      frame->next_child = child->next_sibling;
      push_node(&stack, &count, &capacity, child);
      continue;
    }
    if (!frame->children_done) {
      putchar(']');
      frame->children_done = 1;
      if (frame->node->template_content) {
        fputs(",\"content\":", stdout);
        push_node(&stack, &count, &capacity, frame->node->template_content);
        continue;
      }
    }
    putchar('}');
    count--;
  }
  free(stack);
  putchar('\n');
  html_document_free(document);
  if (fflush(stdout) || ferror(stdout)) {
    zx_error("cannot write HTML document tree");
  }
}
