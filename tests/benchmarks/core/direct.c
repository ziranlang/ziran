/* These calls go straight to the shared C99 kernels, without a language adapter. */
#include "bytes/ieee754.h"
#include "color/ziran_color.h"
#include "crypto/sha512.h"
#include "math/ziran_linalg.h"
#include "statistics/density.h"
#include "statistics/moments.h"
#include "statistics/mt19937.h"
#include "text/uri.h"
#include "time/gregorian.h"
#include "zip/deflate.h"
#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error Core verification needs assertions enabled
#endif

static void binary16(void) {
  for (int i = 0; i <= 65535; i++) {
    uint8_t in[] = {(uint8_t)i, (uint8_t)(i >> 8)}, out[2];
    double x = ziran_unpack_float(in, 2);
    int nan = (i & 0x7c00) == 0x7c00 && (i & 1023);
    assert((isnan(x) != 0) == nan);
    ziran_pack_float_ordered(out, x, 2, 1);
    if (nan) {
      assert(isnan(ziran_unpack_float_ordered(out, 2, 1)));
    } else {
      assert(out[0] == in[1] && out[1] == in[0]);
    }
  }
}

static void calendar(void) {
  for (int i = 1; i <= 3652059; i++) {
    int y, m, d;
    ziran_ord_to_ymd(i, &y, &m, &d);
    assert(y >= 1 && y <= 9999 && d >= 1 && d <= ziran_days_in_month(y, m));
    assert(ziran_ymd_to_ord(y, m, d) == i &&
           ziran_day_ordinal(y * 10000 + m * 100 + d) == i - 719163);
    assert(ziran_weekday_of(y, m, d) == (i - 1) % 7);
  }
}

static void colors(void) {
  for (int i = 0; i < 1000; i++) {
    double rgb[] = {i % 10 * 0.1, i / 10 % 10 * 0.1, i / 100 * 0.1}, a[3], b[3];
    for (int mode = 0; mode <= 4; mode += 2) {
      assert(zx_color_convert(mode, rgb, a) && zx_color_convert(mode + 1, a, b));
      for (int j = 0; j < 3; j++) {
        assert(fabs(rgb[j] - b[j]) < 1e-12);
      }
    }
  }
}

static void matrix(void) {
  for (int i = -32; i <= 32; i++) {
    double complex a[] = {i, 2, 3, 4};
    double logdet;
    int pivots[2];
    double complex sign = ziran_la_lu_factor(a, 2, pivots, &logdet);
    assert(cabs(sign * exp(logdet) - (4 * i - 6)) < 1e-10);
    double complex rhs[] = {i + 4, 11};
    ziran_la_lu_solve(a, 2, pivots, rhs, 1);
    assert(cabs(rhs[0] - 1) < 1e-10 && cabs(rhs[1] - 2) < 1e-10);
  }
}

static void gaussian_quantiles(void) {
  assert(ziran_kernel_quantile(ZIRAN_KERNEL_GAUSSIAN, 0.5) == 0);
  assert(fabs(ziran_kernel_quantile(ZIRAN_KERNEL_GAUSSIAN, 0x1p-1074) +
              38.467405617144344) < 5e-14);
  double previous = -INFINITY;
  for (int i = 1; i < 65536; ++i) {
    double p = i / 65536.0;
    double q = ziran_kernel_quantile(ZIRAN_KERNEL_GAUSSIAN, p);
    assert(q > previous && q == -ziran_kernel_quantile(ZIRAN_KERNEL_GAUSSIAN, 1 - p));
    assert(fabs(0.5 * erfc(-q / sqrt(2)) - p) < 1e-15);
    previous = q;
  }
}

static void kernel_quantiles(void) {
  /* 90-digit reference inversion at the smallest positive upper-tail distance
   * below 1. Polynomial kernels use the regularized incomplete beta integral. */
  const double lower[] = {-0x1.ffffffffffffep-1, -0x1.ffffff8000000p-1,
                          -0x1.ffffff977d0a4p-1, -0x1.ffff6a4a459ebp-1,
                          -0x1.fff4efc89af87p-1, -0x1.ffffff8cc26f6p-1};
  for (int kind = ZIRAN_KERNEL_RECTANGULAR; kind <= ZIRAN_KERNEL_COSINE; ++kind) {
    double q = ziran_kernel_quantile(kind, 0x1p-53);
    assert(fabs(q - lower[kind - ZIRAN_KERNEL_RECTANGULAR]) < 4e-16);
    assert(ziran_kernel_quantile(kind, 1 - 0x1p-53) == -q);
    assert(ziran_kernel_quantile(kind, 0x1p-1074) == -1);
    assert(ziran_kernel_quantile(kind, .5) == 0);
    assert(ziran_kernel_value(kind, 0, 1) == .5);
    double previous = -1;
    for (int i = 1; i <= 4096; ++i) {
      double p = i / 8192.;
      double x = ziran_kernel_quantile(kind, p);
      assert(x > previous && x == -ziran_kernel_quantile(kind, 1 - p));
      assert(fabs(ziran_kernel_value(kind, x, 1) - p) < 1e-15);
      previous = x;
    }
    for (int i = 53; i >= 2; --i) {
      double x = ziran_kernel_quantile(kind, .5 - ldexp(1, -i));
      assert(x < previous);
      previous = x;
    }
  }
  double q = ziran_kernel_quantile(ZIRAN_KERNEL_SIGMOID, 0x1p-53);
  assert(q == -ziran_kernel_quantile(ZIRAN_KERNEL_SIGMOID, 1 - 0x1p-53));
  assert(fabs(q + 36.285217864387646) < 1e-13);
}

int main(void) {
  gaussian_quantiles();
  kernel_quantiles();
  binary16();
  calendar();
  colors();
  matrix();
  uint32_t seed[] = {42}, state[624];
  ziran_mt_seed(state, seed, 1);
  ziran_mt_twist(state);
  assert(ziran_mt_temper(state[0]) == 2746317213U);
  double x[] = {1, 2, 4, 8, 6, 2}, means[2], out[4];
  ziran_covariance_matrix(x, 2, 3, 2, 1, means, out);
  assert(fabs(out[1] + 1) < 1e-14 && out[1] == out[2]);
  const char *url = "https://example.org/a?x#y";
  ZiranUri uri;
  ziran_uri_split(url, strlen(url), 1, &uri);
  assert(uri.scheme_len == 5 && uri.authority_len == 11 && uri.path_len == 2);
  assert(url[uri.query] == 'x' && url[uri.fragment] == 'y');
  char *resolved = ziran_uri_merge_path("/a/b/c", "../x/./y", 1, 0);
  assert(resolved && strcmp(resolved, "/a/x/y") == 0);
  free(resolved);
  const uint8_t *digits = (const uint8_t *)"123456789";
  assert(ziran_zip_crc32(0, digits, 9) == 0xcbf43926U);
  assert(ziran_zip_crc32(ziran_zip_crc32(0, digits, 4), digits + 4, 5) == 0xcbf43926U);
  uint8_t digest[64];
  zx_sha512_bytes((const uint8_t *)"abc", 3, digest);
  for (int i = 0; i < 64; i++) {
    printf("%02x", digest[i]);
  }
  puts("");
  return 0;
}
