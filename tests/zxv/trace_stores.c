/* In a typed store the first operand is a width, not an output register.
 * A byte store must leave register zero (the static base) alone. */
#include <assert.h>
#include <zx.h>

static unsigned char tabs[80];
static int counts[12];

static void stops(int width) {
  for (int i = 0; i < 80; i += width) {
    tabs[i / 8] |= 1 << (i % 8);
  }
}

static void increment(int n) {
  for (int i = 0; i < n; i++) {
    counts[i % 12]++;
  }
}

int main(void) {
  stops(8);
  stops(5);
  for (int i = 0; i < 80; i++) {
    assert(((tabs[i / 8] >> (i % 8)) & 1) == (i % 8 == 0 || i % 5 == 0));
  }
  /* The last iteration cannot run twice on the way out of a batch. */
  increment(4099);
  for (int i = 0; i < 12; i++) {
    assert(counts[i] == 341 + (i < 7));
  }
  zxv_print(zx("PASS typed loop stores"));
  return 0;
}
