#!/usr/bin/env python3
"""Run standalone C99 numeric correctness; no ZX values, runner or adapters."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r"""
#include "sum.h"
#include "range.h"
#include "random.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

int main(void) {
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


def main():
    with tempfile.TemporaryDirectory(prefix="ziran-math-core-test-") as temporary:
        directory = Path(temporary)
        source, binary = directory / "core.c", directory / "core"
        source.write_text(SOURCE)
        command = shlex.split(os.environ.get("CC", "cc"))
        subprocess.run(command + ["-std=c99", "-pedantic", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "modules/math"), str(source), "-lm", "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
