#include "internal.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef union {
  void *pointer;
  long double number;
} HtmlAlignment;

struct HtmlBlock {
  HtmlBlock *previous;
  size_t used;
  size_t capacity;
  HtmlAlignment alignment;
  unsigned char bytes[];
};

void *html_allocate(HtmlParser *parser, size_t size) {
  size_t alignment = sizeof(HtmlAlignment);
  if (size > SIZE_MAX - alignment - sizeof(HtmlBlock)) {
    longjmp(parser->allocation_failure, 1);
  }
  size_t remainder = size % alignment;
  size += remainder ? alignment - remainder : 0;
  HtmlBlock *block = parser->document->storage;
  if (!block || size > block->capacity - block->used) {
    size_t capacity = size > 8192 ? size : 8192;
    HtmlBlock *next = malloc(sizeof *next + capacity);
    if (!next) {
      longjmp(parser->allocation_failure, 1);
    }
    next->previous = block;
    next->used = 0;
    next->capacity = capacity;
    parser->document->storage = next;
    block = next;
  }
  unsigned char *result = block->bytes + block->used;
  block->used += size;
  return result;
}

char *html_copy(HtmlParser *parser, const char *text, size_t length) {
  if (length == SIZE_MAX) {
    longjmp(parser->allocation_failure, 1);
  }
  char *result = html_allocate(parser, length + 1);
  if (length) {
    memcpy(result, text, length);
  }
  result[length] = 0;
  return result;
}

void html_document_free(HtmlDocument *document) {
  if (!document) {
    return;
  }
  HtmlBlock *block = document->storage;
  while (block) {
    HtmlBlock *previous = block->previous;
    free(block);
    block = previous;
  }
  free(document);
}

const HtmlNode *html_document_root(const HtmlDocument *document) {
  return document ? &document->root.node : NULL;
}

const char *html_element_attribute(const HtmlNode *node, const char *name) {
  if (!node || node->type != HTML_ELEMENT) {
    return NULL;
  }
  for (const HtmlAttribute *attribute = node->attributes; attribute;
       attribute = attribute->next) {
    if (html_ascii_equal(attribute->name, name)) {
      return attribute->value;
    }
  }
  return NULL;
}

int html_space(unsigned char byte) {
  return byte == '\t' || byte == '\n' || byte == '\f' || byte == '\r' || byte == ' ';
}

unsigned char html_ascii_lower(unsigned char byte) {
  return byte >= 'A' && byte <= 'Z' ? byte + ('a' - 'A') : byte;
}

int html_ascii_equal(const char *left, const char *right) {
  while (*left && html_ascii_lower(*left) == html_ascii_lower(*right)) {
    left++;
    right++;
  }
  return !*left && !*right;
}

void html_append_byte(HtmlParser *parser, unsigned char byte) {
  if (parser->buffer_length == parser->buffer_capacity) {
    if (parser->buffer_capacity > SIZE_MAX / 2) {
      longjmp(parser->allocation_failure, 1);
    }
    size_t capacity = parser->buffer_capacity ? parser->buffer_capacity * 2 : 64;
    char *data = html_allocate(parser, capacity);
    if (parser->buffer_length) {
      memcpy(data, parser->buffer, parser->buffer_length);
    }
    parser->buffer = data;
    parser->buffer_capacity = capacity;
  }
  parser->buffer[parser->buffer_length++] = (char)byte;
}

void html_append_codepoint(HtmlParser *parser, unsigned long codepoint) {
  if (codepoint <= 0x7f) {
    html_append_byte(parser, codepoint);
  } else if (codepoint <= 0x7ff) {
    html_append_byte(parser, 0xc0 | (codepoint >> 6));
    html_append_byte(parser, 0x80 | (codepoint & 0x3f));
  } else if (codepoint <= 0xffff) {
    html_append_byte(parser, 0xe0 | (codepoint >> 12));
    html_append_byte(parser, 0x80 | ((codepoint >> 6) & 0x3f));
    html_append_byte(parser, 0x80 | (codepoint & 0x3f));
  } else {
    html_append_byte(parser, 0xf0 | (codepoint >> 18));
    html_append_byte(parser, 0x80 | ((codepoint >> 12) & 0x3f));
    html_append_byte(parser, 0x80 | ((codepoint >> 6) & 0x3f));
    html_append_byte(parser, 0x80 | (codepoint & 0x3f));
  }
}

/* Decode a known UTF-8 stream and normalize newlines before tokenization. An
   invalid continuation byte is left for the next decoder iteration. */
void html_preprocess(HtmlParser *parser, const char *input, size_t length) {
  const unsigned char *bytes = (const unsigned char *)input;
  size_t at =
      !parser->fragment && length >= 3 && !memcmp(bytes, "\xef\xbb\xbf", 3) ? 3 : 0;
  while (at < length) {
    unsigned char lead = bytes[at++];
    if (lead == '\r') {
      if (at < length && bytes[at] == '\n') {
        at++;
      }
      html_append_byte(parser, '\n');
    } else if (lead < 0x80) {
      html_append_byte(parser, lead);
    } else {
      size_t remaining = lead >= 0xc2 && lead <= 0xdf   ? 1
                         : lead >= 0xe0 && lead <= 0xef ? 2
                         : lead >= 0xf0 && lead <= 0xf4 ? 3
                                                        : 0;
      if (!remaining) {
        html_append_codepoint(parser, 0xfffd);
        continue;
      }
      unsigned long codepoint = lead & (0x7f >> (remaining + 1));
      unsigned char lower = lead == 0xe0 ? 0xa0 : lead == 0xf0 ? 0x90 : 0x80;
      unsigned char upper = lead == 0xed ? 0x9f : lead == 0xf4 ? 0x8f : 0xbf;
      while (remaining && at < length && bytes[at] >= lower && bytes[at] <= upper) {
        codepoint = (codepoint << 6) | (bytes[at++] & 0x3f);
        remaining--;
        lower = 0x80;
        upper = 0xbf;
      }
      html_append_codepoint(parser, remaining ? 0xfffd : codepoint);
    }
  }
  parser->length = parser->buffer_length;
  parser->input = html_copy(parser, parser->buffer, parser->buffer_length);
  parser->buffer_length = 0;
}
