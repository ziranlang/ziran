/* Direct C99 checks for the module-owned UTF-16 escape algorithms. */
#include <assert.h>
#include <stdio.h>
#include "../../modules/javascript/regexp_escape.h"

static void ascii(const uint16_t *input, size_t count, int source,
                  const char *expected) {
  uint16_t output[256];
  size_t length = js_regexp_escape_units(input, count, NULL, source);
  assert(length == strlen(expected));
  assert(length < sizeof output / sizeof *output);
  assert(js_regexp_escape_units(input, count, output, source) == length);
  for (size_t i = 0; i < length; i++) {
    assert(output[i] == (unsigned char)expected[i]);
  }
}

int main(void) {
  ascii(NULL, 0, 0, "");
  ascii(NULL, 0, 1, "(?:)");
  const uint16_t syntax[] = {'a', '-', 'z', ' ', '/', '\n', 0xd800};
  ascii(syntax, 7, 0, "\\x61\\x2dz\\x20\\/\\n\\ud800");
  const uint16_t all_syntax[] = {'^', '$', '\\', '.', '*', '+', '?', '(',
                                 ')', '[', ']',  '{', '}', '|', '/'};
  ascii(all_syntax, 15, 0, "\\^\\$\\\\\\.\\*\\+\\?\\(\\)\\[\\]\\{\\}\\|\\/");
  const uint16_t separators[] = {0xa0, 0x2028, 0x2029, 0xfeff, 0, '\t'};
  uint16_t output[64];
  /* NUL remains a literal unit; the non-ASCII spaces must be escaped. */
  const uint16_t nul[] = {0};
  assert(js_regexp_escape_units(nul, 1, output, 0) == 1 && output[0] == 0);
  ascii(separators, 4, 0, "\\xa0\\u2028\\u2029\\ufeff");
  const uint16_t lone[] = {0xdfff};
  ascii(lone, 1, 0, "\\udfff");
  const uint16_t pair[] = {0xd83d, 0xde00};
  assert(js_regexp_escape_units(pair, 2, output, 0) == 2);
  assert(output[0] == pair[0] && output[1] == pair[1]);
  const uint16_t source[] = {'[', '/', ']', '/', '\n', '\r', 0x2028, 0x2029};
  ascii(source, 8, 1, "[/]\\/\\n\\r\\u2028\\u2029");
  const uint16_t escaped[] = {'\\', '/', '[', '\\', ']', '/', ']'};
  ascii(escaped, 7, 1, "\\/[\\]/]");
  const uint16_t digit[] = {'1', 'a'};
  ascii(digit, 2, 0, "\\x31a");
  puts("RegExp module escape: 12 UTF-16 cases passed");
  return 0;
}
