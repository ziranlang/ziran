/* Descriptor imports must preserve anonymous names and rebase local edges. */
#include "compiler/semantics/types/type_records.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void zx_error(const char *message, ...) {
  (void)message;
  abort();
}

static uint32_t resolve(void *context, uint32_t index) {
  unsigned *calls = context;
  assert(index < 5); /* UINT32_MAX is a name sentinel, never a string index. */
  (*calls)++;
  return index + 10;
}

int main(void) {
  uint32_t input[] = {
      ZX_TYPE_SCALAR,
      ZX_NUMBER, /* 0 */
      ZX_TYPE_ARRAY,
      0, /* 2 */
      ZX_TYPE_OBJECT,
      UINT32_MAX,
      1,
      0,
      2,
      2, /* 4 */
      ZX_TYPE_NAMED,
      1, /* 10 */
      ZX_TYPE_FUNCTION,
      2,
      4,
      10,
      2,
      ZX_TYPE_FN_PARAM_FLAGS,
      2, /* 12 */
      ZX_TYPE_UNION,
      2,
      4,
      12, /* 19 */
      ZX_TYPE_ALIAS,
      2,
      19, /* 23 */
      ZX_TYPE_LITERAL,
      3,
      3, /* 26 */
      ZX_TYPE_OBJECT,
      4,
      0, /* 29 */
      ZX_TYPE_FUNCTION,
      1,
      0,
      0,
      ZX_TYPE_FN_PARAM_FLAGS | ZX_TYPE_FN_PROPERTIES,
      1,
      4, /* 32: optional mask precedes properties */
      ZX_TYPE_FUNCTION,
      0,
      0,
      ZX_TYPE_FN_PROPERTIES,
      4, /* 39: properties without an optional mask */
      ZX_TYPE_PROMISE,
      19, /* 44: Promise<union> */
      ZX_TYPE_PROMISE,
      44 /* 46: Promise<Promise<union>> */
  };
  uint32_t original[sizeof input / sizeof *input];
  memcpy(original, input, sizeof input);
  ZxProgram source = {
      .descriptors = input, .descriptor_words = 48, .descriptor_count = 13};
  ZxProgram host = {.descriptor_words = 2, .descriptor_count = 1};
  host.descriptors = malloc(2 * sizeof *host.descriptors);
  assert(host.descriptors);
  host.descriptors[0] = ZX_TYPE_SCALAR;
  host.descriptors[1] = ZX_STRING;
  unsigned calls = 0;
  for (unsigned pass = 0; pass < 2; pass++) {
    uint32_t base = host.descriptor_words;
    type_records_merge(&host, &source, resolve, &calls);
    uint32_t expected[sizeof input / sizeof *input];
    memcpy(expected, original, sizeof input);
    unsigned edges[] = {3, 8, 14, 15, 16, 21, 22, 25, 34, 35, 38, 41, 43, 45, 47};
    for (unsigned i = 0; i < sizeof edges / sizeof *edges; i++) {
      expected[edges[i]] += base;
    }
    unsigned names[] = {7, 11, 24, 28, 30};
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) {
      expected[names[i]] += 10;
    }
    assert(!memcmp(host.descriptors + base, expected, sizeof expected));
    assert(!memcmp(input, original, sizeof input));
    assert(host.descriptors[0] == ZX_TYPE_SCALAR);
    assert(host.descriptors[1] == ZX_STRING);
    assert(host.descriptor_count == 1 + (pass + 1) * 13);
  }
  assert(calls == 10);
  free(host.descriptors);
  puts("PASS descriptor merge: anonymous names, all child edges, repeated imports, "
       "unchanged source/host");
  return 0;
}
