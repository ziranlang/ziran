#ifndef ZIRAN_CSS_NUMERIC_H
#define ZIRAN_CSS_NUMERIC_H

#include "syntax.h"

/* Resolved dimensions used by CSS values and mathematical functions. */
typedef enum {
  CSS_NUM_NUMBER,
  CSS_NUM_PX,
  CSS_NUM_PERCENT,
  CSS_NUM_DEG,
  CSS_NUM_SECONDS,
  CSS_NUM_HZ,
  CSS_NUM_DPPX
} CssNumericUnit;

typedef struct {
  double value;
  CssNumericUnit unit;
} CssNumeric;

typedef struct {
  double em, rem;
  double viewport_width, viewport_height;
  double lh;
} CssNumericContext;

/* Retain infinities and NaN until the consuming property resolves its range. */
int css_numeric_calculate(const char *, const CssNumericContext *, CssNumeric *);

/* Rejects malformed syntax, incompatible dimensions and non-finite results. */
int css_numeric_read(const char *, const CssNumericContext *, CssNumeric *);

int css_numeric_length(const char *, const CssNumericContext *, int, int *);

#endif
