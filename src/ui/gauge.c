#include "gauge.h"
#include "../numeric_text.h"
#include "tree.h"
#include <math.h>

GaugeKind ui_gauge_kind(const Node *n) {
  if (ui_node_tag(n, "progress")) {
    return GAUGE_PROGRESS;
  }
  return ui_node_tag(n, "meter") ? GAUGE_METER : GAUGE_NONE;
}

static int digit(char c) {
  return c >= '0' && c <= '9';
}

/* The HTML parsing rules accept a decimal prefix, not C hexadecimal notation
 * or nonfinite spellings. The authoring grammar for these attributes is stricter. */
static double floating_attribute(const Node *n, int key, double initial) {
  const SemAttr *a = ui_node_attribute(n, key);
  if (!a) {
    return initial;
  }
  if (a->type == SEM_INT) {
    return a->int_value;
  }
  if (a->type != SEM_STRING) {
    return initial;
  }
  const char *start = a->str;
  while (*start == ' ' || *start == '\t' || *start == '\n' || *start == '\r' ||
         *start == '\f') {
    start++;
  }
  const char *digits = start + (*start == '+' || *start == '-');
  if (!digit(*digits) && (*digits != '.' || !digit(digits[1]))) {
    return initial;
  }
  if (digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
    return 0;
  }
  double value = ascii_strtod(start, NULL);
  return isfinite(value) ? value : initial;
}

static double clamp(double value, double min, double max) {
  return fmin(max, fmax(min, value));
}

static double position(double value, double min, double max) {
  if (min == max) {
    return 0;
  }
  if (!isfinite(max - min)) {
    return (value / 2 - min / 2) / (max / 2 - min / 2);
  }
  return (value - min) / (max - min);
}

GaugeModel ui_gauge_model(const Node *n, GaugeKind kind) {
  GaugeModel gauge = {0};
  if (kind == GAUGE_PROGRESS) {
    gauge.max = floating_attribute(n, SEM_MAX, 1);
    if (gauge.max <= 0) {
      gauge.max = 1;
    }
    gauge.value = clamp(floating_attribute(n, SEM_VALUE, 0), 0, gauge.max);
    gauge.position = ui_node_attribute(n, SEM_VALUE) ? gauge.value / gauge.max : -1;
    return gauge;
  }

  gauge.min = floating_attribute(n, SEM_MIN, 0);
  gauge.max = fmax(gauge.min, floating_attribute(n, SEM_MAX, 1));
  gauge.value = clamp(floating_attribute(n, SEM_VALUE, 0), gauge.min, gauge.max);
  gauge.low = clamp(floating_attribute(n, SEM_LOW, gauge.min), gauge.min, gauge.max);
  gauge.high = clamp(floating_attribute(n, SEM_HIGH, gauge.max), gauge.low, gauge.max);
  double midpoint = isfinite(gauge.max - gauge.min)
                        ? gauge.min + (gauge.max - gauge.min) / 2
                        : gauge.min / 2 + gauge.max / 2;
  gauge.optimum =
      clamp(floating_attribute(n, SEM_OPTIMUM, midpoint), gauge.min, gauge.max);
  gauge.position = position(gauge.value, gauge.min, gauge.max);

  if (gauge.optimum < gauge.low) {
    gauge.region = gauge.value <= gauge.low    ? GAUGE_OPTIMUM
                   : gauge.value <= gauge.high ? GAUGE_SUBOPTIMAL
                                               : GAUGE_POOR;
  } else if (gauge.optimum > gauge.high) {
    gauge.region = gauge.value >= gauge.high  ? GAUGE_OPTIMUM
                   : gauge.value >= gauge.low ? GAUGE_SUBOPTIMAL
                                              : GAUGE_POOR;
  } else if (gauge.value < gauge.low || gauge.value > gauge.high) {
    gauge.region = GAUGE_SUBOPTIMAL;
  }
  return gauge;
}
