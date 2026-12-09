#include "range.h"
#include "../numeric_text.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <strings.h>

/* HTML floating-point values exclude C extensions such as hex, inf and NaN. */
static int number(const char *text, long double *out) {
  const char *p = text;
  if (*p == '-') {
    p++;
  }
  int digits = 0;
  while (*p >= '0' && *p <= '9') {
    digits++;
    p++;
  }
  if (*p == '.') {
    p++;
    int fraction = 0;
    while (*p >= '0' && *p <= '9') {
      fraction++;
      p++;
    }
    if (!fraction) {
      return 0;
    }
    digits += fraction;
  }
  if (!digits) {
    return 0;
  }
  if (*p == 'e' || *p == 'E') {
    p++;
    if (*p == '-' || *p == '+') {
      p++;
    }
    int exponent = 0;
    while (*p >= '0' && *p <= '9') {
      exponent++;
      p++;
    }
    if (!exponent) {
      return 0;
    }
  }
  if (*p) {
    return 0;
  }
  long double value = ascii_strtold(text, NULL);
  if (!isfinite((double)value)) {
    return 0;
  }
  if ((double)value == 0) {
    value = 0;
  }
  *out = value;
  return 1;
}

double range_clamp(const RangeModel *r, double value) {
  long double v =
      isfinite(value) ? value : (long double)r->min / 2 + (long double)r->max / 2;
  if (v < r->min) {
    v = r->min;
  }
  if (v > r->max) {
    v = r->max;
  }
  if (!r->any && r->min < r->max) {
    /* Long double intermediates avoid overflow for finite double ranges. */
    long double step = r->step, base = r->base, delta = v - base;
    long double remainder =
        isfinite(delta) ? fmodl(delta, step) : fmodl(v / 2 - base / 2, step / 2) * 2;
    if (remainder < 0) {
      remainder += step;
    }
    long double lower = v - remainder, upper = v + (step - remainder);
    /* Decimal steps and endpoints arrive as doubles. Allow their rounding
     * error, including positive-direction ties, without erasing small steps. */
    long double scale = fmaxl(fmaxl(fabsl(v), fabsl(base)), step);
    long double tolerance = fminl(step / 1000000, 8 * LDBL_EPSILON * scale);
    long double tie = fminl(step / 1000000, 8 * DBL_EPSILON * scale);
    if (lower < r->min - tolerance) {
      if (upper <= r->max + tolerance) {
        v = upper;
      }
    } else if (upper > r->max + tolerance) {
      v = lower;
    } else {
      v = v - lower < upper - v - tie ? lower : upper;
    }
  }
  if (v < r->min) {
    v = r->min;
  }
  if (v > r->max) {
    v = r->max;
  }
  return (double)v;
}

RangeModel range_model(const char *min, const char *max, const char *step,
                       const char *initial, const char *value) {
  RangeModel r = {.min = 0, .max = 100, .step = 1};
  long double first = NAN, current = NAN;
  int has_min = number(min, &r.min);
  number(max, &r.max);
  if (r.max < r.min) {
    r.max = r.min;
  }
  if (!number(step, &r.step) || r.step <= 0) {
    r.step = 1;
  }
  r.any = !strcasecmp(step, "any");
  number(initial, &first);
  r.base = has_min ? r.min : isfinite(first) ? first : 0;
  number(value, &current);
  r.value = range_clamp(&r, current);
  return r;
}
