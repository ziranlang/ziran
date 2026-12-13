/* zxv_string decodes C strings built at run time. String literals take a
 * separate path, so every input here is copied into allocated memory. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <ziran_value.h>

static zx_value decode(const char *bytes, size_t length) {
  char *copy = malloc(length + 1);
  memcpy(copy, bytes, length);
  copy[length] = 0;
  zx_value result = zxv_string(copy);
  free(copy);
  return result;
}

static unsigned int unit(zx_value text, double index) {
  return (unsigned int)zxv_char_code(text, index);
}

int main(void) {
  /* a, e acute, euro sign, U+1F600, a malformed byte, b */
  const char mixed[] = "a\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80\xff"
                       "b";
  zx_value text = decode(mixed, sizeof mixed - 1);
  assert(zxv_length(text) == 7);
  assert(unit(text, 1) == 0xe9);
  assert(unit(text, 2) == 0x20ac);
  assert(unit(text, 3) == 0xd83d);
  assert(unit(text, 4) == 0xde00);
  assert(unit(text, 5) == 0xfffd);
  assert(unit(text, 6) == 'b');

  /* One megabyte of text with a surrogate pair on the 4096-unit boundary. */
  size_t length = 1000000;
  char *large = malloc(length);
  memset(large, 'x', length);
  memcpy(large + 4095, "\xf0\x9f\x98\x80", 4);
  zx_value big = decode(large, length);
  free(large);
  assert(zxv_length(big) == length - 2);
  assert(unit(big, 4094) == 'x');
  assert(unit(big, 4095) == 0xd83d);
  assert(unit(big, 4096) == 0xde00);
  assert(unit(big, 4097) == 'x');
  assert(unit(big, length - 3) == 'x');

  assert(zxv_length(decode("", 0)) == 0);
  zxv_print(zxv_string("ok"));
  return 0;
}
