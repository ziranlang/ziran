#include <assert.h>
static int calls;

static int effect(void) {
  calls++;
  return 999;
}

int main(void) {
  int n = 1;
  effect();
  for (int i = 0; i < 7; i++) {
    int previous = n;
    if (i % 2 == 0) {
      n = previous + 6;
    } else {
      n = previous + 6;
    }
  }
  assert(n == 43 && calls == 1);
  return 0;
}
