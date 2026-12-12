/* Floating-point functions map to exact ZX builtin operations except where
 * docs/c99.md documents the deviation. */
#ifndef ZIRAN_C99_MATH_H
#define ZIRAN_C99_MATH_H
#include <float.h>
#include <fenv.h>
#include <limits.h>

#define M_E 2.7182818284590452354
#define M_LOG2E 1.4426950408889634074
#define M_LOG10E 0.43429448190325182765
#define M_LN2 0.69314718055994530942
#define M_LN10 2.30258509299404568402
#define M_PI 3.14159265358979323846
#define M_PI_2 1.57079632679489661923
#define M_PI_4 0.78539816339744830962
#define M_1_PI 0.31830988618379067154
#define M_2_PI 0.63661977236758134308
#define M_2_SQRTPI 1.12837916709551257390
#define M_SQRT2 1.41421356237309504880
#define M_SQRT1_2 0.70710678118654752440

double fabs(double);
double floor(double);
double ceil(double);
double fmod(double, double);
double sin(double);
double cos(double);
double tan(double);
double asin(double);
double acos(double);
double atan(double);
double atan2(double, double);
double pow(double, double);
double exp(double);
double log(double);
double log2(double);
double log10(double);
double sqrt(double);
double cbrt(double);
double hypot(double, double);

/* Explicit rounding functions honor the portable environment. */
static inline double rint(double value) {
  if (value == 0.0) {
    return value;
  }
  int mode = fegetround();
  if (mode == FE_DOWNWARD || (mode == FE_TOWARDZERO && value > 0)) {
    return floor(value);
  }
  if (mode == FE_UPWARD || mode == FE_TOWARDZERO) {
    return ceil(value);
  }
  double lower = floor(value);
  double fraction = value - lower;
  double nearest = fraction > 0.5 || (fraction == 0.5 && fmod(lower, 2.0) != 0.0)
                       ? lower + 1.0
                       : lower;
  return nearest == 0.0 && value < 0.0 ? -0.0 : nearest;
}

double acosh(double);
double asinh(double);
double atanh(double);
double sinh(double);
double cosh(double);
double tanh(double);
double log1p(double);
double expm1(double);
double trunc(double);
typedef float float_t;
typedef double double_t;
#define INFINITY (1.0f / 0.0f)
#define NAN (0.0f / 0.0f)
#define HUGE_VAL ((double)INFINITY)
#define HUGE_VALF INFINITY
#define HUGE_VALL HUGE_VAL
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define FP_ILOGB0 INT_MIN
#define FP_ILOGBNAN INT_MAX

static inline int isnan(double x) {
  return x != x;
}

static inline int isinf(double x) {
  return fabs(x) > DBL_MAX;
}

static inline int isfinite(double x) {
  return fabs(x) <= DBL_MAX;
}

static inline int signbit(double x) {
  return x < 0 || (x == 0 && 1.0 / x < 0);
}

static inline int __classify(double x, double min) {
  if (isnan(x)) {
    return FP_NAN;
  }
  if (isinf(x)) {
    return FP_INFINITE;
  }
  if (x == 0) {
    return FP_ZERO;
  }
  return fabs(x) < min ? FP_SUBNORMAL : FP_NORMAL;
}

#define fpclassify(x) __classify((x), sizeof(x) == sizeof(float) ? FLT_MIN : DBL_MIN)
#define isnormal(x) (fpclassify(x) == FP_NORMAL)

static inline int isunordered(double a, double b) {
  return isnan(a) || isnan(b);
}

static inline int isgreater(double a, double b) {
  return a > b;
}

static inline int isgreaterequal(double a, double b) {
  return a >= b;
}

static inline int isless(double a, double b) {
  return a < b;
}

static inline int islessequal(double a, double b) {
  return a <= b;
}

static inline int islessgreater(double a, double b) {
  return a < b || a > b;
}

static inline double copysign(double x, double y) {
  return signbit(y) ? -fabs(x) : fabs(x);
}

static inline double nan(const char *tag) {
  (void)tag;
  return NAN;
}

static inline double exp2(double x) {
  return pow(2.0, x);
}

static inline double nearbyint(double x) {
  return rint(x);
}

static inline long lrint(double x) {
  return (long)rint(x);
}

static inline long long llrint(double x) {
  return (long long)rint(x);
}

static inline double round(double x) {
  double magnitude = fabs(x), base = floor(magnitude);
  return copysign(magnitude - base >= 0.5 ? base + 1.0 : base, x);
}

static inline long lround(double x) {
  return (long)round(x);
}

static inline long long llround(double x) {
  return (long long)round(x);
}

static inline double fdim(double x, double y) {
  return isunordered(x, y) ? NAN : x > y ? x - y : 0.0;
}

static inline double fmax(double x, double y) {
  return isnan(y) || x > y || (x == y && !signbit(x)) ? x : y;
}

static inline double fmin(double x, double y) {
  return isnan(y) || x < y || (x == y && signbit(x)) ? x : y;
}

static inline double modf(double x, double *whole) {
  *whole = trunc(x);
  return copysign(isinf(x) ? 0.0 : x - *whole, x);
}

/* Reduce the exponent in exact powers of two to avoid intermediate overflow
 * when both the input and its final scaled value are representable. */
static inline double scalbn(double x, int n) {
  if (!isfinite(x) || x == 0) {
    return x;
  }
  if (n > 2098) {
    return copysign(INFINITY, x);
  }
  if (n < -2098) {
    return copysign(0.0, x);
  }
  while (n > 1023) {
    x *= 0x1p1023;
    n -= 1023;
  }
  while (n < -1022) {
    x *= 0x1p-969;
    n += 969;
  }
  return x * pow(2.0, n);
}

static inline double ldexp(double x, int n) {
  return scalbn(x, n);
}

static inline double frexp(double x, int *exponent) {
  int e = 0;
  if (x != 0 && isfinite(x)) {
    while (fabs(x) >= 0x1p32) {
      x *= 0x1p-32;
      e += 32;
    }
    while (fabs(x) < 0x1p-32) {
      x *= 0x1p32;
      e -= 32;
    }
    while (fabs(x) >= 1.0) {
      x *= 0.5;
      e++;
    }
    while (fabs(x) < 0.5) {
      x *= 2.0;
      e--;
    }
  }
  *exponent = e;
  return x;
}

static inline int ilogb(double x) {
  if (x == 0) {
    return FP_ILOGB0;
  }
  if (!isfinite(x)) {
    return isnan(x) ? FP_ILOGBNAN : INT_MAX;
  }
  int e;
  frexp(x, &e);
  return e - 1;
}

static inline double logb(double x) {
  if (x == 0) {
    return -INFINITY;
  }
  return isfinite(x) ? (double)ilogb(x) : fabs(x);
}

static inline double nextafter(double x, double y) {
  if (isunordered(x, y)) {
    return x + y;
  }
  if (x == y) {
    return y;
  }
  if (isinf(x)) {
    return copysign(DBL_MAX, x);
  }
  double step = DBL_MIN * DBL_EPSILON;
  if (fabs(x) > DBL_MIN) {
    int e;
    double fraction = frexp(fabs(x), &e);
    if (fraction == 0.5 && ((x > 0) == (x > y))) {
      e--;
    }
    step = scalbn(1.0, e - DBL_MANT_DIG);
  }
  return x < y ? x + step : x - step;
}

static inline double nexttoward(double x, long double y) {
  return nextafter(x, y);
}

/* Retain low quotient bits by reducing against eight divisors first. */
static inline double remquo(double x, double y, int *quo) {
  *quo = 0;
  if (!isfinite(x) || isnan(y) || y == 0) {
    return NAN;
  }
  if (isinf(y)) {
    return x;
  }
  double d = fabs(y), r = fabs(x);
  if (d <= DBL_MAX / 8) {
    r = fmod(r, 8 * d);
  }
  int q = 0;
  while (r >= d) {
    r -= d;
    q++;
  }
  if (r > d - r || (r == d - r && (q & 1))) {
    r -= d;
    q++;
  }
  *quo = signbit(x) == signbit(y) ? q : -q;
  return signbit(x) ? -r : r;
}

static inline double remainder(double x, double y) {
  int q;
  return remquo(x, y, &q);
}

/* Evaluate the lower incomplete gamma by its series near zero. For the
 * upper tail use the continued fraction so erfc does not lose small values
 * to subtraction. Both functions use shape 1/2. */
static inline double __erf_positive(double x, int complement) {
  if (isnan(x)) {
    return x;
  }
  if (x >= 28) {
    return complement ? 0 : 1;
  }
  double t = x * x, factor = x * exp(-t) / sqrt(M_PI);
  if (t < 1.5) {
    double term = 2, sum = term;
    for (int i = 1; i < 128; i++) {
      term *= t / (i + 0.5);
      sum += term;
      if (term <= DBL_EPSILON * sum) {
        break;
      }
    }
    return complement ? 1 - factor * sum : factor * sum;
  }
  double b = t + 0.5, c = 1 / DBL_MIN, d = 1 / b, h = d;
  for (int i = 1; i <= 256; i++) {
    double a = -i * (i - 0.5);
    b += 2;
    d = 1 / (b + a * d);
    c = b + a / c;
    h *= d * c;
    if (fabs(d * c - 1) <= DBL_EPSILON) {
      break;
    }
  }
  return complement ? factor * h : 1 - factor * h;
}

static inline double erf(double x) {
  return copysign(__erf_positive(fabs(x), 0), x);
}

static inline double erfc(double x) {
  double tail = __erf_positive(fabs(x), 1);
  return x < 0 ? 2 - tail : tail;
}

/* Shift to the asymptotic range before applying the Bernoulli corrections
 * to Stirling's series. Reflection supplies the negative half-line. */
static inline double lgamma(double x) {
  if (!isfinite(x)) {
    return fabs(x);
  }
  if (x <= 0) {
    if (x == floor(x)) {
      return HUGE_VAL;
    }
    return log(M_PI) - log(fabs(sin(M_PI * fmod(x, 2)))) - lgamma(1 - x);
  }
  if (x == 1 || x == 2) {
    return 0;
  }
  double scale = 0;
  while (x < 12) {
    scale -= log(x);
    x++;
  }
  double z = 1 / (x * x);
  double correction =
      1.0 / 12 -
      z * (1.0 / 360 -
           z * (1.0 / 1260 - z * (1.0 / 1680 - z * (1.0 / 1188 - z * 691 / 360360))));
  return scale + (x - 0.5) * log(x) - x + 0.5 * log(2 * M_PI) + correction / x;
}

static inline double tgamma(double x) {
  if (!x) {
    return 1 / x;
  }
  if (x < 0 && x == floor(x)) {
    return NAN;
  }
  if (x > 0 && x <= 171 && x == floor(x)) {
    double product = 1;
    while (x > 1) {
      product *= --x;
    }
    return product;
  }
  double value = exp(lgamma(x));
  return x < 0 && sin(M_PI * fmod(x, 2)) < 0 ? -value : value;
}

/* Dekker's split retains the product residual. Align the operands by powers
 * of two to avoid intermediate overflow, then compensate the addition. */
static inline double fma(double x, double y, double z) {
  if (!isfinite(x) || !isfinite(y) || !isfinite(z) || !x || !y || !z) {
    return x * y + z;
  }
  int ex, ey, ez;
  double a = frexp(x, &ex), b = frexp(y, &ey), c = frexp(z, &ez);
  int scale = ex + ey;
  if (ez - scale > 55) {
    return z;
  }
  if (scale - ez > 110) {
    return x * y;
  }
  c = scalbn(c, ez - scale);
  double split = 134217729 * a;
  double ah = split - (split - a), al = a - ah;
  split = 134217729 * b;
  double bh = split - (split - b), bl = b - bh;
  double p = a * b, sum = p + c;
  double residual = ((ah * bh - p) + ah * bl + al * bh) + al * bl;
  double rest = fabs(p) >= fabs(c) ? (p - sum) + c : (c - sum) + p;
  return scalbn(sum + (rest + residual), scale);
}
#endif
