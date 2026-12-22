/* Typed floor, ceil, trunc and sqrt against whole-number arithmetic, with the
 * sign of zero, NaN and numbers too large to have a fraction. */
#include <assert.h>
#include <math.h>
#include <stdint.h>

static double whole(double x, int up, int down) {
  if (!(x > -0x1p52 && x < 0x1p52)) {
    return x;
  }
  double result = (double)(int64_t)x;
  if (down && result > x) {
    result -= 1;
  }
  if (up && result < x) {
    result += 1;
  }
  return result == 0 ? copysign(0.0, x) : result;
}

static int same(double a, double b) {
  return (a != a && b != b) || (a == b && signbit(a) == signbit(b));
}

static void check(double x) {
  assert(same(trunc(x), whole(x, 0, 0)));
  assert(same(floor(x), whole(x, 0, 1)));
  assert(same(ceil(x), whole(x, 1, 0)));
  if (x > 0 && x < 0x1p26) {
    double root = floor(x);
    assert(same(sqrt(root * root), root));
  }
}

int main(void) {
  static const double edges[] = {0.0,    0.3,         0.5,    1,      1.5,   2.999,
                                 0x1p51, 0x1p51 + .5, 0x1p52, 0x1p53, 1e300, 5e-324};
  for (int i = 0; i < (int)(sizeof edges / sizeof *edges); i++) {
    check(edges[i]);
    check(-edges[i]);
  }
  check(INFINITY);
  check(-INFINITY);
  check(NAN);
  assert(signbit(ceil(-0.5)) && signbit(sqrt(-0.0)) && !signbit(floor(0.5)));
  assert(isnan(sqrt(-1.0)) && sqrt(INFINITY) == INFINITY && sqrt(2.0) == M_SQRT2);
  unsigned state = 1;
  for (int i = 0; i < 20000; i++) {
    state = state * 1664525u + 1013904223u;
    check(((double)state - 0x1p31) / (double)(1u << (state >> 27)));
  }
  return 0;
}
