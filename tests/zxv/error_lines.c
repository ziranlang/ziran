/* An error names the line of the statement it happens in, also inside a macro. */
#include <assert.h>

#define CHECK(value, line) assert((value) && __LINE__ == (line))

static int inner(int x) {
  assert(x > 0);
  CHECK(x > 1, 8);
  assert(x > 2);
  return x;
}

static int outer(int x) {
  int y = x + 1;
  return inner(x) + y;
}

int main(void) {
  int a = 2;
  a += outer(a);
  return a;
}
