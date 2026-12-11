/* Floating-point functions map to exact ZX builtin operations except where
 * docs/c99.md documents the deviation. */
#ifndef ZIRAN_C99_MATH_H
#define ZIRAN_C99_MATH_H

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

/* ZX always uses the default round-to-nearest mode. */
static inline double rint(double value) {
  if (value == 0.0) {
    return value;
  }
  double lower = floor(value);
  double fraction = value - lower;
  double nearest = fraction > 0.5 || (fraction == 0.5 && fmod(lower, 2.0) != 0.0)
                       ? lower + 1.0
                       : lower;
  return nearest == 0.0 && value < 0.0 ? -0.0 : nearest;
}

#endif
