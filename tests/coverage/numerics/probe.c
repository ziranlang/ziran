/* Native consumers of the SDK headers. No alternate numerical implementation. */
#include "bytes/ieee754.h"
#include "math/digits.h"
#include "math/libm.h"
#include "math/scalar.h"
#include "math/sum.h"
#include "math/ziran_linalg.h"

void pack(uint8_t *out, double value, int width, int big) {
  ziran_pack_float_ordered(out, value, width, big);
}

double unpack(const uint8_t *in, int width, int big) {
  return ziran_unpack_float_ordered(in, width, big);
}

double total(const double *values, int n) {
  ZiranSum acc;
  ziran_sum_init(&acc);
  for (int i = 0; i < n; i++) {
    if (!ziran_sum_add(&acc, values[i])) {
      return NAN;
    }
  }
  return ziran_sum_result(&acc, 0);
}

#define UNARY(f)                                                                       \
  double probe_##f(double x) {                                                         \
    return ziran_##f(x);                                                               \
  }
#define BINARY(f)                                                                      \
  double probe_##f(double x, double y) {                                               \
    return ziran_##f(x, y);                                                            \
  }
UNARY(acos)
UNARY(acosh)
UNARY(asin)
UNARY(asinh)
UNARY(atan)
UNARY(atanh)
UNARY(cbrt)
UNARY(cos)
UNARY(cosh)
UNARY(exp)
UNARY(expm1)
UNARY(log)
UNARY(log10)
UNARY(log1p)
UNARY(log2)
UNARY(sin)
UNARY(sinh)
UNARY(tan)
UNARY(tanh)
BINARY(atan2)
BINARY(hypot)
BINARY(pow)

void product(const double complex *a, const double complex *b, double complex *c, int m,
             int n, int p) {
  ziran_la_mm(a, b, c, m, n, p);
}

int solve(double complex *a, double complex *b, int n, int cols) {
  int pivots[n];
  double logdet;
  if (!ziran_la_lu_factor(a, n, pivots, &logdet)) {
    return 0;
  }
  ziran_la_lu_solve(a, n, pivots, b, cols);
  return 1;
}

int cholesky(const double complex *a, double complex *out, int n, int upper) {
  return ziran_la_cholesky(a, n, out, upper);
}

int singular(const double complex *a, double *out, int m, int n) {
  double complex work[m * n];
  return ziran_la_jacobi_svd(a, m, n, out, NULL, NULL, 0, work);
}

void ecma_numbers(double x, double y, double *out) {
  out[0] = ziran_modulo_u32(x);
  out[1] = ziran_signed32(ziran_modulo_u32(x));
  out[2] = ziran_scalar(ZIRAN_ROUND_HALF_UP, x, y);
  out[3] = ziran_scalar(ZIRAN_SIGN, x, y);
  out[4] = ziran_scalar(ZIRAN_CLZ32, x, y);
  out[5] = ziran_scalar(ZIRAN_IMUL, x, y);
  out[6] = ziran_scalar(ZIRAN_FROUND, x, y);
  out[7] = ziran_scalar(ZIRAN_MINIMUM, x, y);
  out[8] = ziran_scalar(ZIRAN_MAXIMUM, x, y);
}

int shortest(double x, char *digits, int *exponent) {
  return ziran_shortest_digits(x, digits, exponent);
}

void qr(double complex *r, double complex *q, int m, int n) {
  int k = ziran_la_min(m, n);
  double complex tau[k];
  ziran_la_householder(r, m, n, q, k, tau);
}

int inverse_svd(const double complex *a, double complex *out, int m, int n) {
  int k = ziran_la_min(m, n), rank = 0;
  double s[k];
  double complex u[m * k], v[n * k];
  if (!ziran_la_jacobi_svd(a, m, n, s, u, v, 0, NULL)) {
    return 0;
  }
  while (rank < k && s[rank] > s[0] * 1e-15) {
    rank++;
  }
  ziran_la_pinv(u, s, v, m, n, rank, out);
  return 1;
}

int hermitian(double complex *a, double complex *q, int n, int upper) {
  return ziran_la_symmetric(a, n, q, upper);
}
