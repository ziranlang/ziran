#include "numeric.h"
#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>

typedef struct {
  const char *text;
  const CssNumericContext *context;
  unsigned depth, terms;
  const int *percentage_basis;
} NumericParser;

static int sum(NumericParser *, CssNumeric *);

static int spaces(NumericParser *p) {
  const char *start = p->text;
  for (;;) {
    while (isspace((unsigned char)*p->text)) {
      p->text++;
    }
    if (p->text[0] != '/' || p->text[1] != '*') {
      break;
    }
    const char *end = strstr(p->text + 2, "*/");
    if (!end) {
      return -1;
    }
    p->text = end + 2;
  }
  return p->text != start;
}

static int identifier(NumericParser *p, char *out, size_t capacity) {
  return css_ident_read(&p->text, out, capacity);
}

static int number(NumericParser *p, double *out) {
  return css_number_read(&p->text, out);
}

static int dimension(NumericParser *p, CssNumeric *out) {
  if (!number(p, &out->value)) {
    return 0;
  }
  out->unit = CSS_NUM_NUMBER;
  if (*p->text == '%') {
    if (p->percentage_basis) {
      out->value *= *p->percentage_basis / 100.0;
      out->unit = CSS_NUM_PX;
    } else {
      out->unit = CSS_NUM_PERCENT;
    }
    p->text++;
    return 1;
  }
  if (!isalpha((unsigned char)*p->text) && *p->text != '\\') {
    return 1;
  }
  char unit[16];
  if (!identifier(p, unit, sizeof unit)) {
    return 0;
  }
  const CssNumericContext *c = p->context;

  static const struct {
    const char *name;
    CssNumericUnit unit;
    double scale;
  } absolute[] = {{"px", CSS_NUM_PX, 1},
                  {"in", CSS_NUM_PX, 96},
                  {"cm", CSS_NUM_PX, 96 / 2.54},
                  {"mm", CSS_NUM_PX, 96 / 25.4},
                  {"q", CSS_NUM_PX, 96 / 101.6},
                  {"pt", CSS_NUM_PX, 96 / 72.0},
                  {"pc", CSS_NUM_PX, 16},
                  {"deg", CSS_NUM_DEG, 1},
                  {"grad", CSS_NUM_DEG, .9},
                  {"turn", CSS_NUM_DEG, 360},
                  {"rad", CSS_NUM_DEG, 180 / 3.14159265358979323846},
                  {"s", CSS_NUM_SECONDS, 1},
                  {"ms", CSS_NUM_SECONDS, .001},
                  {"Hz", CSS_NUM_HZ, 1},
                  {"kHz", CSS_NUM_HZ, 1000},
                  {"dppx", CSS_NUM_DPPX, 1},
                  {"x", CSS_NUM_DPPX, 1},
                  {"dpi", CSS_NUM_DPPX, 1 / 96.0},
                  {"dpcm", CSS_NUM_DPPX, 2.54 / 96.0}};

  for (size_t i = 0; i < sizeof absolute / sizeof *absolute; i++) {
    if (!strcasecmp(unit, absolute[i].name)) {
      out->unit = absolute[i].unit;
      out->value *= absolute[i].scale;
      return isfinite(out->value);
    }
  }
  double scale;
  if (!strcasecmp(unit, "em")) {
    scale = c->em;
  } else if (!strcasecmp(unit, "rem")) {
    scale = c->rem;
  } else if (!strcasecmp(unit, "lh")) {
    scale = c->lh > 0 ? c->lh : 1.2 * c->em;
  } else if (!strcasecmp(unit, "vw")) {
    scale = c->viewport_width / 100;
  } else if (!strcasecmp(unit, "vh")) {
    scale = c->viewport_height / 100;
  } else if (!strcasecmp(unit, "vmin")) {
    scale = fmin(c->viewport_width, c->viewport_height) / 100;
  } else if (!strcasecmp(unit, "vmax")) {
    scale = fmax(c->viewport_width, c->viewport_height) / 100;
  } else {
    return 0;
  }
  out->unit = CSS_NUM_PX;
  out->value *= scale;
  return isfinite(out->value);
}

static int same_units(const CssNumeric *values, size_t count) {
  for (size_t i = 1; i < count; i++) {
    if (values[i].unit != values[0].unit) {
      return 0;
    }
  }
  return 1;
}

static int evaluate(const char *name, CssNumeric *a, size_t n, const char *strategy,
                    CssNumeric *out) {
  const double pi = 3.14159265358979323846;
  if (!n) {
    return 0;
  }
  *out = a[0];
  if (!strcasecmp(name, "calc")) {
    return n == 1;
  }
  if (!strcasecmp(name, "min") || !strcasecmp(name, "max") ||
      !strcasecmp(name, "hypot")) {
    if (!same_units(a, n)) {
      return 0;
    }
    for (size_t i = 1; i < n; i++) {
      if (isnan(out->value) || isnan(a[i].value)) {
        out->value = NAN;
        break;
      }
      out->value = !strcasecmp(name, "min")   ? fmin(out->value, a[i].value)
                   : !strcasecmp(name, "max") ? fmax(out->value, a[i].value)
                                              : hypot(out->value, a[i].value);
    }
    if (n == 1 && !strcasecmp(name, "hypot")) {
      out->value = fabs(out->value);
    }
  } else if (!strcasecmp(name, "clamp")) {
    if (n != 3 || !same_units(a, n)) {
      return 0;
    }
    out->value = isnan(a[0].value) || isnan(a[1].value) || isnan(a[2].value)
                     ? NAN
                     : fmax(a[0].value, fmin(a[1].value, a[2].value));
  } else if (!strcasecmp(name, "abs") || !strcasecmp(name, "sign")) {
    if (n != 1) {
      return 0;
    }
    if (!strcasecmp(name, "abs")) {
      out->value = fabs(out->value);
    } else {
      out->unit = CSS_NUM_NUMBER;
      out->value = out->value > 0 ? 1 : out->value < 0 ? -1 : out->value;
    }
  } else if (!strcasecmp(name, "round")) {
    if ((n != 2 && (n != 1 || a[0].unit != CSS_NUM_NUMBER)) || !same_units(a, n)) {
      return 0;
    }
    double interval = n == 2 ? a[1].value : 1;
    if (interval <= 0) {
      return 0;
    }
    double quotient = a[0].value / interval;
    double rounded;
    if (!strcasecmp(strategy, "nearest")) {
      rounded = floor(quotient + .5);
    } else if (!strcasecmp(strategy, "up")) {
      rounded = ceil(quotient);
    } else if (!strcasecmp(strategy, "down")) {
      rounded = floor(quotient);
    } else if (!strcasecmp(strategy, "to-zero")) {
      rounded = trunc(quotient);
    } else {
      return 0;
    }
    out->value = rounded * interval;
  } else if (!strcasecmp(name, "mod") || !strcasecmp(name, "rem")) {
    if (n != 2 || !same_units(a, n) || !a[1].value) {
      return 0;
    }
    out->value = fmod(a[0].value, a[1].value);
    if (!strcasecmp(name, "mod") && out->value &&
        signbit(out->value) != signbit(a[1].value)) {
      out->value += a[1].value;
    }
  } else if (!strcasecmp(name, "sin") || !strcasecmp(name, "cos") ||
             !strcasecmp(name, "tan")) {
    if (n != 1 || (a[0].unit != CSS_NUM_NUMBER && a[0].unit != CSS_NUM_DEG)) {
      return 0;
    }
    double radians = a[0].value * (a[0].unit == CSS_NUM_DEG ? pi / 180 : 1);
    out->unit = CSS_NUM_NUMBER;
    out->value = !strcasecmp(name, "sin")   ? sin(radians)
                 : !strcasecmp(name, "cos") ? cos(radians)
                                            : tan(radians);
  } else if (!strcasecmp(name, "asin") || !strcasecmp(name, "acos") ||
             !strcasecmp(name, "atan")) {
    if (n != 1 || a[0].unit != CSS_NUM_NUMBER) {
      return 0;
    }
    out->unit = CSS_NUM_DEG;
    out->value = (!strcasecmp(name, "asin")   ? asin(a[0].value)
                  : !strcasecmp(name, "acos") ? acos(a[0].value)
                                              : atan(a[0].value)) *
                 180 / pi;
  } else if (!strcasecmp(name, "atan2")) {
    if (n != 2 || !same_units(a, n)) {
      return 0;
    }
    out->unit = CSS_NUM_DEG;
    out->value = atan2(a[0].value, a[1].value) * 180 / pi;
  } else if (!strcasecmp(name, "pow") || !strcasecmp(name, "log") ||
             !strcasecmp(name, "sqrt") || !strcasecmp(name, "exp")) {
    for (size_t i = 0; i < n; i++) {
      if (a[i].unit != CSS_NUM_NUMBER) {
        return 0;
      }
    }
    if (!strcasecmp(name, "pow")) {
      if (n != 2) {
        return 0;
      }
      out->value = pow(a[0].value, a[1].value);
    } else if (!strcasecmp(name, "log")) {
      if (n > 2) {
        return 0;
      }
      out->value = log(a[0].value);
      if (n == 2) {
        out->value /= log(a[1].value);
      }
    } else {
      if (n != 1) {
        return 0;
      }
      out->value = !strcasecmp(name, "sqrt") ? sqrt(a[0].value) : exp(a[0].value);
    }
  } else if (!strcasecmp(name, "progress")) {
    if (n != 3 || !same_units(a, n) || a[1].value == a[2].value) {
      return 0;
    }
    out->unit = CSS_NUM_NUMBER;
    out->value =
        fmax(0, fmin(1, (a[0].value - a[1].value) / (a[2].value - a[1].value)));
  } else {
    return 0;
  }
  return 1;
}

static int function(NumericParser *p, const char *name, CssNumeric *out) {
  CssNumeric arguments[32];
  size_t count = 0;
  char strategy[16] = "nearest";
  if (spaces(p) < 0) {
    return 0;
  }
  if (!strcasecmp(name, "round")) {
    const char *start = p->text;
    if (identifier(p, strategy, sizeof strategy) &&
        (!strcasecmp(strategy, "nearest") || !strcasecmp(strategy, "up") ||
         !strcasecmp(strategy, "down") || !strcasecmp(strategy, "to-zero"))) {
      if (spaces(p) < 0 || *p->text != ',') {
        return 0;
      }
      p->text++;
    } else {
      strcpy(strategy, "nearest");
      p->text = start;
    }
  }
  for (;;) {
    if (count == sizeof arguments / sizeof *arguments || !sum(p, &arguments[count++]) ||
        spaces(p) < 0) {
      return 0;
    }
    if (*p->text == ')') {
      p->text++;
      return evaluate(name, arguments, count, strategy, out);
    }
    if (*p->text != ',') {
      return 0;
    }
    p->text++;
  }
}

static int primary(NumericParser *p, CssNumeric *out) {
  if (++p->depth > 64 || ++p->terms > 4096 || spaces(p) < 0) {
    return 0;
  }
  int ok;
  char name[32];
  const char *start = p->text;
  if (*p->text == '(') {
    p->text++;
    ok = sum(p, out) && spaces(p) >= 0 && *p->text == ')';
    if (ok) {
      p->text++;
    }
  } else if (identifier(p, name, sizeof name)) {
    if (*p->text == '(') {
      p->text++;
      ok = function(p, name, out);
    } else if (p->depth > 1) {
      static const struct {
        const char *name;
        double value;
      } constants[] = {{"pi", 3.14159265358979323846},
                       {"e", 2.71828182845904523536},
                       {"infinity", INFINITY},
                       {"-infinity", -INFINITY},
                       {"nan", NAN}};

      ok = 0;
      for (size_t i = 0; i < sizeof constants / sizeof *constants; i++) {
        if (!strcasecmp(name, constants[i].name)) {
          *out = (CssNumeric){constants[i].value, CSS_NUM_NUMBER};
          ok = 1;
          break;
        }
      }
    } else {
      ok = 0;
    }
  } else {
    ok = p->text == start && dimension(p, out);
  }
  p->depth--;
  return ok;
}

static int product(NumericParser *p, CssNumeric *out) {
  if (!primary(p, out)) {
    return 0;
  }
  for (;;) {
    const char *before = p->text;
    if (spaces(p) < 0) {
      return 0;
    }
    char op = *p->text;
    if (op != '*' && op != '/') {
      p->text = before;
      return 1;
    }
    p->text++;
    CssNumeric right;
    if (!primary(p, &right)) {
      return 0;
    }
    if (op == '*') {
      if (out->unit != CSS_NUM_NUMBER && right.unit != CSS_NUM_NUMBER) {
        return 0;
      }
      if (out->unit == CSS_NUM_NUMBER) {
        out->unit = right.unit;
      }
      out->value *= right.value;
    } else {
      if (right.unit != CSS_NUM_NUMBER) {
        if (out->unit != right.unit) {
          return 0;
        }
        out->unit = CSS_NUM_NUMBER;
      }
      if (right.value != 0) {
        out->value /= right.value;
      } else if (out->value == 0 || isnan(out->value)) {
        out->value = NAN;
      } else {
        out->value = copysign(INFINITY, out->value) * copysign(1, right.value);
      }
    }
  }
}

static int sum(NumericParser *p, CssNumeric *out) {
  if (!product(p, out)) {
    return 0;
  }
  for (;;) {
    int before = spaces(p);
    if (before < 0) {
      return 0;
    }
    char op = *p->text;
    if (op != '+' && op != '-') {
      return 1;
    }
    p->text++;
    if (!before || spaces(p) <= 0) {
      return 0;
    }
    CssNumeric right;
    if (!product(p, &right) || right.unit != out->unit) {
      return 0;
    }
    out->value += op == '+' ? right.value : -right.value;
  }
}

static int calculate(const char *text, const CssNumericContext *context,
                     const int *basis, CssNumeric *out) {
  NumericParser parser = {.text = text, .context = context, .percentage_basis = basis};
  CssNumeric result;
  if (!text || !context || spaces(&parser) < 0 || *parser.text == '(' ||
      !primary(&parser, &result) || spaces(&parser) < 0 || *parser.text) {
    return 0;
  }
  *out = result;
  return 1;
}

int css_numeric_calculate(const char *text, const CssNumericContext *context,
                          CssNumeric *out) {
  return calculate(text, context, NULL, out);
}

int css_numeric_length(const char *text, const CssNumericContext *context, int basis,
                       int *pixels) {
  CssNumeric result;
  if (!calculate(text, context, &basis, &result) || result.unit != CSS_NUM_PX ||
      !isfinite(result.value)) {
    return 0;
  }
  *pixels = result.value < 0       ? 0
            : result.value > 32767 ? 32767
                                   : (int)(result.value + 0.5);
  return 1;
}

int css_numeric_read(const char *text, const CssNumericContext *context,
                     CssNumeric *out) {
  CssNumeric result;
  if (!css_numeric_calculate(text, context, &result) || !isfinite(result.value)) {
    return 0;
  }
  *out = result;
  return 1;
}
