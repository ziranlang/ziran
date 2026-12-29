/* Uniformly spaced probabilities. Forward checks are outside the timed loop. */
#include "../../../modules/statistics/density.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

#ifdef NDEBUG
#error Quantile verification needs assertions enabled
#endif

int main(void) {
  enum { count = 65536 };

  static double result[count];
  const char *names[] = {"rectangular", "triangular", "parabolic",
                         "quartic",     "triweight",  "cosine"};
  for (int kind = ZIRAN_KERNEL_RECTANGULAR; kind <= ZIRAN_KERNEL_COSINE; ++kind) {
    clock_t start = clock();
    for (int i = 0; i < count; ++i) {
      result[i] = ziran_kernel_quantile(kind, (i + 0.5) / count);
    }
    double ns = (clock() - start) * 1e9 / CLOCKS_PER_SEC / count;
    double max_error = 0, sum = 0;
    for (int i = 0; i < count; ++i) {
      double x = result[i], p = (i + 0.5) / count;
      assert(x > -1 && x < 1 && (!i || x > result[i - 1]));
      assert(x == -result[count - 1 - i]);
      max_error = fmax(max_error, fabs(ziran_kernel_value(kind, x, 1) - p));
      sum += x * x;
    }
    assert(max_error < 1e-15);
    printf("%s %.2f ns/call, max error %.3g, sumsq %.12g\n",
           names[kind - ZIRAN_KERNEL_RECTANGULAR], ns, max_error, sum);
  }
  return 0;
}
