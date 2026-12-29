/* Compare the ZX runner with native C for address sums, surviving pointers,
 * negative byte loads and dependent reads through a chain of objects. */
#include <stdint.h>
#include <stdio.h>

typedef struct Link {
  struct Link *next;
  unsigned char bytes[16];
} Link;

static volatile unsigned index_mask = 15;

int main(void) {
  Link links[7];
  for (unsigned i = 0; i < 7; ++i) {
    links[i].next = &links[(i + 3) % 7];
    for (unsigned j = 0; j < 16; ++j) {
      links[i].bytes[j] = (unsigned char)(i * 53 + j * 19);
    }
  }
  uint32_t result = 0;
  Link *current = links;
  for (unsigned i = 0; i < 100000; ++i) {
    unsigned index = (i ^ result) & index_mask;
    unsigned char *p = current->next->next->bytes + index;
    uint32_t byte = *p;
    result = result * 33u + byte + (int8_t)current->bytes[index];
    result ^= (uint32_t)(p - current->next->next->bytes);
    current = current->next;
  }
  printf("%u\n", result);
  return 0;
}
