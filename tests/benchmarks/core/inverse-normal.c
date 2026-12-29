/* Run with a C99 compiler at -O2, linked with -lm. Timings are process CPU. */
#include "../../../modules/math/special.h"
#include "../../../modules/statistics/density.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

static double gaussian(double p) {
  return ziran_kernel_quantile(ZIRAN_KERNEL_GAUSSIAN, p);
}

static void measure(const char *name, double (*inverse)(double), double scale,
                    double offset) {
  enum { count = 65536 };

  double sum = 0, max_error = 0;
  double result[count];
  clock_t start = clock();
  for (int i = 0; i < count; ++i) {
    double p = (i + 0.5) / count;
    result[i] = inverse(scale * p + offset);
  }
  double ns = (clock() - start) * 1e9 / CLOCKS_PER_SEC / count;
  for (int i = 0; i < count; ++i) {
    double p = (i + 0.5) / count;
    double x = result[i];
    double actual = inverse == gaussian ? 0.5 * erfc(-x / sqrt(2))
                    : offset == 0       ? erfc(x)
                                        : erf(x);
    assert(isfinite(x));
    max_error = fmax(max_error, fabs(actual - (scale * p + offset)));
    sum += x * x;
  }
  assert(max_error < 4e-15);
  printf("%s %.2f ns/call, max error %.3g, sumsq %.12g\n", name, ns, max_error, sum);
}

int main(void) {
  measure("erfinv", ziran_special_inverse_erf, 2, -1);
  measure("erfcinv", ziran_special_inverse_erfc, 2, 0);
  measure("gaussian", gaussian, 1, 0);
  return 0;
}
