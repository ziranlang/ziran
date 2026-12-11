#include "../../../src/ui/html/document.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int valid_parents(const HtmlNode *parent) {
  const HtmlNode *node = parent->first_child;
  while (node) {
    if (node->template_content &&
        (node->type != HTML_ELEMENT || strcmp(node->name, "template") ||
         node->first_child || node->template_content->type != HTML_DOCUMENT_FRAGMENT ||
         node->template_content->parent || !valid_parents(node->template_content))) {
      return 0;
    }
    if (node->first_child) {
      if (node->first_child->parent != node) {
        return 0;
      }
      node = node->first_child;
      continue;
    }
    while (node->parent != parent && !node->next_sibling) {
      node = node->parent;
    }
    if (node->next_sibling && node->next_sibling->parent != node->parent) {
      return 0;
    }
    node = node->next_sibling;
  }
  return !parent->first_child || parent->first_child->parent == parent;
}

int main(int argc, char **argv) {
  if (argc != 3 && argc != 4) {
    return 2;
  }
  char *input = NULL;
  size_t length = 0;
  for (;;) {
    if (length > SIZE_MAX - 4097) {
      free(input);
      return 2;
    }
    char *next = realloc(input, length + 4097);
    if (!next) {
      free(input);
      return 2;
    }
    input = next;
    size_t count = fread(input + length, 1, 4096, stdin);
    length += count;
    if (!count) {
      break;
    }
  }
  if (ferror(stdin)) {
    free(input);
    return 2;
  }
  HtmlNode form = {.type = HTML_ELEMENT, .name = "form"};
  HtmlNode context = {
      .type = HTML_ELEMENT, .name = argv[2], .parent = argc == 4 ? &form : NULL};
  HtmlDocument *document = !strcmp(argv[1], "document")
                               ? html_document_parse(input, length)
                               : html_fragment_parse(&context, input, length);
  free(input);
  if (!document) {
    return 1;
  }
  const HtmlNode *root = html_document_root(document);
  if (!valid_parents(root) ||
      root->type !=
          (!strcmp(argv[1], "document") ? HTML_DOCUMENT : HTML_DOCUMENT_FRAGMENT)) {
    html_document_free(document);
    return 1;
  }
  size_t size = 0;
  char *serialized = html_serialize_children(root, &size);
  int pass = serialized && size == strlen(serialized) &&
             fwrite(serialized, 1, size, stdout) == size && !fflush(stdout);
  free(serialized);
  html_document_free(document);
  return pass ? 0 : 1;
}
