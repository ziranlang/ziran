/* Find the next separator from varying start positions in a byte string. */
#include <stdio.h>

static unsigned scan(const unsigned char *text, unsigned at) {
  while (text[at] != 9) {
    at++;
  }
  return at;
}

int main(void) {
  unsigned char text[1056];
  for (unsigned i = 0; i < sizeof text; i++) {
    text[i] = (i * 109u + 89u) & 31u;
  }
  unsigned sum = 0;
  for (unsigned i = 0; i < 625000; i++) {
    sum += scan(text, i & 1023u);
  }
  printf("%u\n", sum);
  return 0;
}
