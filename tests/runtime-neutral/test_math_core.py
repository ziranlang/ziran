#!/usr/bin/env python3
"""Run standalone C99 numeric correctness; no ZX values, runner or adapters."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r"""
#include "sum.h"
#include "scalar.h"
#include "decimal.h"
#include <stdlib.h>
#include "ziran_math.h"
#include "range.h"
#include "random.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static uint64_t state = 81923;
static unsigned next(void) { state = state * UINT64_C(6364136223846793005) + 1; return (unsigned)(state >> 32); }
static void check(const char *digits, size_t n, int exponent) {
  char text[1500];
  snprintf(text, sizeof text, "%.*se%d", (int)n, digits, exponent);
  double expected = strtod(text, NULL), actual = ziran_decimal(digits, n, exponent);
  if (memcmp(&expected, &actual, sizeof actual)) {
    fprintf(stderr, "decimal mismatch %s: %a != %a\n", text, actual, expected);
    exit(1);
  }
}
static void decimal_test(void) {
  const char *edges[] = {"0","1","5","25","123456789012345678901234567890","9007199254740993","17976931348623157","22250738585072014","49406564584124654"};
  for (size_t i = 0; i < sizeof edges / sizeof *edges; i++) {
    for (int e = -1425; e < 325; e++) check(edges[i], strlen(edges[i]), e);
  }
  char digits[1301];
  for (int trial = 0; trial < 10000; trial++) {
    size_t n = 1 + next() % 1300;
    for (size_t j = 0; j < n; j++) digits[j] = (char)('0' + next() % 10);
    digits[n] = 0;
    check(digits, n, (int)(next() % 680) - 350 - (int)n);
  }
  /* Exact midpoint at 1, then a nonzero digit beyond the retained prefix. */
  const char *mid = "100000000000000011102230246251565404236316680908203125";
  memset(digits, '0', 1200);
  memcpy(digits, mid, strlen(mid));
  digits[1199] = '1';
  check(digits, 1200, -1199);
  digits[1199] = '0';
  check(digits, 1200, -1199);
  puts("PASS exact decimal conversion: 25752 strtod differential vectors incl long-prefix midpoint/sticky rounding");
}

/* Hex digits with a binary exponent against the C library's hex strtod. */
static void scaled_check(const char *digits, size_t n, int exponent) {
  char text[1500];
  snprintf(text, sizeof text, "0x%.*sp%d", (int)n, digits, exponent);
  double expected = strtod(text, NULL), actual = ziran_radix_scaled(digits, n, 4, exponent);
  if (memcmp(&expected, &actual, sizeof actual)) {
    /* C libraries before glibc 2.41 misround some subnormals. The caller decides exactly. */
    printf("RADIX %s %a %a\n", text, actual, expected);
  }
}
static void scaled_test(void) {
  const char *edges[] = {"0", "1", "8", "f", "10000000000000", "1fffffffffffff", "20000000000001",
                         "1000000000000080", "1000000000000180", "17ffffffffffff8", "ffffffffffffffffff",
                         "100000000000000000000000001", "fffffffffffff8", "0000001"};
  unsigned count = 0;
  for (size_t i = 0; i < sizeof edges / sizeof *edges; i++) {
    for (int e = -1180; e < 1090; e++, count++) scaled_check(edges[i], strlen(edges[i]), e);
  }
  char digits[301];
  const char *hex = "0123456789abcdef";
  for (int trial = 0; trial < 20000; trial++, count++) {
    size_t n = 1 + next() % 300;
    for (size_t j = 0; j < n; j++) digits[j] = hex[next() % 16];
    digits[n] = 0;
    scaled_check(digits, n, (int)(next() % 2300) - 1150 - 4 * (int)n);
  }
  assert(isnan(ziran_radix_scaled("1g", 2, 4, 0)));
  assert(isnan(ziran_radix_scaled("", 0, 4, 0)));
  printf("PASS exact radix scaling: %u hex strtod differential vectors incl subnormal ties and overflow\n", count);
}

int main(void) {
  decimal_test();
  scaled_test();
  ZiranSum sum, saved;
  volatile double values[] = {1e100, 1, -1e100};
  ziran_sum_init(&sum);
  for (unsigned i = 0; i < 3; ++i) {
    assert(ziran_sum_add(&sum, values[i]));
  }
  assert(ziran_sum_result(&sum, 0) == 1);
  saved = sum;
  assert(!ziran_sum_add(&sum, INFINITY));
  assert(!ziran_sum_add(&sum, NAN));
  assert(!memcmp(&saved, &sum, sizeof sum));

  ziran_sum_init(&sum);
  assert(signbit(ziran_sum_result(&sum, 1)));
  assert(!signbit(ziran_sum_result(&sum, 0)));
  assert(ziran_sum_add(&sum, 1));
  assert(ziran_sum_add(&sum, ldexp(1.0, -53)));
  assert(ziran_sum_result(&sum, 0) == 1); /* nearest, ties to even */
  assert(ziran_sum_add(&sum, ldexp(1.0, -52)));
  assert(ziran_sum_result(&sum, 0) == 1 + ldexp(1.0, -51));
  ziran_sum_init(&sum);
  assert(ziran_sum_add(&sum, ldexp(1.0, -1074)));
  assert(ziran_sum_result(&sum, 0) == ldexp(1.0, -1074));
  sum.count = UINT64_MAX;
  saved = sum;
  assert(!ziran_sum_add(&sum, 1));
  assert(!memcmp(&saved, &sum, sizeof sum));

  assert(isnan(zx_math_pow(2, INFINITY)));
  assert(isnan(zx_math_pow(2, 0.5)));
  assert(zx_math_pow(2, -1) == 0);
  assert(zx_math_pow(2, 10) == 1024);
  assert(isnan(zx_math_gcd(INFINITY, 2)));
  assert(isnan(zx_math_gcd(2, NAN)));
  assert(isnan(zx_math_lcm(INFINITY, 0)));
  assert(zx_math_gcd(54, 24) == 6);
  assert(isnan(zx_math_isqrt(INFINITY)));
  assert(isnan(zx_math_isqrt(NAN)));
  assert(zx_math_isqrt(9007199254740991.0) == 94906265);
  assert(zx_math_isqrt(4294967296.0) == 65536);
  assert(zx_math_isqrt(15) == 3);
  assert(zx_math_isqrt(-1) == 0);
  assert(ziran_round_half_up(0.5) == 1);
  assert(signbit(ziran_round_half_up(-0.5)));
  assert(ziran_round_half_up(4503599627370495.5) == 4503599627370496.0);
  assert(signbit(ziran_sign(-0.0)));
  assert(isnan(ziran_sign(NAN)));
  assert(ziran_modulo_u32(INFINITY) == 0);
  assert(ziran_modulo_u32(NAN) == 0);
  assert(ziran_modulo_u32(-1) == UINT32_MAX);
  assert(ziran_clz32(0) == 32 && ziran_clz32(1) == 31);
  assert(ziran_signed32(UINT32_MAX) == -1);

  ZxRange range = {0}, before;
  assert(zx_range_plan(6, 0, 0, 0, 0, -2, &range));
  assert(range.first == 5 && range.count == 3 && range.stop == -1);
  assert(zx_range_plan(6, 0, 0, 1, -1, -2, &range));
  assert(range.count == 0);
  assert(zx_range_plan(5, 0, 0, 0, 0, LLONG_MIN, &range));
  assert(range.first == 4 && range.count == 1);
  before = range;
  assert(!zx_range_plan(5, 0, 0, 0, 0, 0, &range));
  assert(!memcmp(&before, &range, sizeof range));

  ZxRandom a, b;
  zx_random_seed(&a, 123);
  zx_random_seed(&b, 123);
  for (unsigned i = 0; i < 100; ++i) {
    double x = zx_random_unit(&a), y = zx_random_unit(&b);
    assert(x == y && x >= 0 && x < 1);
  }
  puts("PASS: standalone C99 sum, range and caller-owned random state");
  return 0;
}
"""


def check_radix(output):
    """Settle every difference from the C library's strtod with Python's exact conversion."""
    differences = 0
    for line in output.splitlines():
        if not line.startswith("RADIX "):
            print(line)
            continue
        _, text, actual, library = line.split()
        try:
            exact = float.fromhex(text)
        except OverflowError:
            exact = float("inf")
        if float.fromhex(actual).hex() != exact.hex():
            raise SystemExit(f"radix mismatch {text}: {actual}, exact {exact.hex()}, strtod {library}")
        differences += 1
    if differences:
        print(f"The C library misrounded {differences} hexadecimal inputs that Ziran converts exactly")


def main():
    with tempfile.TemporaryDirectory(prefix="ziran-math-core-test-") as temporary:
        directory = Path(temporary)
        source, binary = directory / "core.c", directory / "core"
        source.write_text(SOURCE)
        command = [str(ROOT / "tests/standalone-cc")]
        subprocess.run(command + ["-std=c99", "-pedantic", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "modules/math"), str(source), str(ROOT / "modules/math/numeric.c"), "-lm", "-o", str(binary)], check=True)
        output = subprocess.run([str(binary)], check=True, stdout=subprocess.PIPE, text=True).stdout
        check_radix(output)
        # Compile the scalar kernels independently of all value adapters.
        for test in ("quaternion", "rotation3", "special"):
            target = directory / test
            subprocess.run(command + [
                "-std=c99", "-pedantic", "-Wall", "-Wextra", "-Werror",
                str(ROOT / "modules/math/tests" / f"{test}.c"), "-lm", "-o", str(target),
            ], check=True)
            subprocess.run([str(target)], check=True)
        # Portable libm: the same digests under any host compiler and flags.
        libm = directory / "libm"
        subprocess.run(command + ["-std=c99", "-pedantic", "-Wall", "-Wextra", "-Werror", str(ROOT / "modules/math/tests/libm.c"), "-lm", "-o", str(libm)], check=True)
        subprocess.run([str(libm)], check=True)


if __name__ == "__main__":
    main()
