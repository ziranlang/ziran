#include "internal.h"
#include <string.h>

typedef struct {
  const char *name;
  unsigned long first;
  unsigned long second;
} HtmlNamedReference;

#include "named-references.inc"

static int digit(unsigned char byte) {
  if (byte >= '0' && byte <= '9') {
    return byte - '0';
  }
  byte = html_ascii_lower(byte);
  return byte >= 'a' && byte <= 'f' ? byte - 'a' + 10 : -1;
}

static int alphanumeric(unsigned char byte) {
  byte = html_ascii_lower(byte);
  return (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9');
}

unsigned short html_windows_1252(unsigned char byte) {
  static const unsigned short replacements[] = {
      0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
      0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008d, 0x017d, 0x008f,
      0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
      0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178};
  return byte >= 0x80 && byte <= 0x9f ? replacements[byte - 0x80] : byte;
}

static int numeric_reference(HtmlParser *parser) {
  size_t at = parser->cursor + 1;
  int base = 10;
  if (at < parser->length && html_ascii_lower(parser->input[at]) == 'x') {
    base = 16;
    at++;
  }
  size_t start = at;
  unsigned long codepoint = 0;
  while (at < parser->length) {
    int value = digit(parser->input[at]);
    if (value < 0 || value >= base) {
      break;
    }
    if (codepoint <= 0x10ffff) {
      codepoint = codepoint * base + value;
    }
    at++;
  }
  if (at == start) {
    return 0;
  }
  if (at < parser->length && parser->input[at] == ';') {
    at++;
  }
  if (!codepoint || codepoint > 0x10ffff ||
      (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
    codepoint = 0xfffd;
  } else if (codepoint >= 0x80 && codepoint <= 0x9f) {
    codepoint = html_windows_1252((unsigned char)codepoint);
  }
  html_append_codepoint(parser, codepoint);
  parser->cursor = at;
  return 1;
}

static const HtmlNamedReference *find_name(const char *name) {
  size_t low = 0, high = sizeof named_references / sizeof named_references[0];
  while (low < high) {
    size_t middle = low + (high - low) / 2;
    int order = strcmp(name, named_references[middle].name);
    if (!order) {
      return &named_references[middle];
    }
    if (order < 0) {
      high = middle;
    } else {
      low = middle + 1;
    }
  }
  return NULL;
}

static int named_reference(HtmlParser *parser, int in_attribute) {
  char name[HTML_NAMED_REFERENCE_MAX + 1];
  size_t length = 0;
  size_t start = parser->cursor;
  while (length < HTML_NAMED_REFERENCE_MAX && length < parser->length - start) {
    unsigned char byte = parser->input[start + length];
    if (!alphanumeric(byte) && byte != ';') {
      break;
    }
    name[length++] = (char)byte;
    if (byte == ';') {
      break;
    }
  }
  while (length) {
    name[length] = 0;
    const HtmlNamedReference *reference = find_name(name);
    if (reference) {
      size_t next = start + length;
      if (in_attribute && name[length - 1] != ';' && next < parser->length &&
          (alphanumeric(parser->input[next]) || parser->input[next] == '=')) {
        return 0;
      }
      html_append_codepoint(parser, reference->first);
      if (reference->second) {
        html_append_codepoint(parser, reference->second);
      }
      parser->cursor = next;
      return 1;
    }
    length--;
  }
  return 0;
}

void html_read_reference(HtmlParser *parser, int in_attribute) {
  int consumed = 0;
  if (parser->cursor < parser->length) {
    consumed = parser->input[parser->cursor] == '#'
                   ? numeric_reference(parser)
                   : named_reference(parser, in_attribute);
  }
  if (!consumed) {
    html_append_byte(parser, '&');
  }
}

size_t html_terminated_reference(const char *input, size_t length, char output[8],
                                 size_t *written) {
  HtmlParser parser = {
      .input = input, .length = length, .buffer = output, .buffer_capacity = 8};
  html_read_reference(&parser, 1);
  if (!parser.cursor || input[parser.cursor - 1] != ';') {
    return 0;
  }
  *written = parser.buffer_length;
  return parser.cursor;
}
