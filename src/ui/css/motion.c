#include "motion.h"
#include "internal.h"
#include <limits.h>
#include <math.h>

const CssEasing css_ease = {
    .kind = CSS_EASE_BEZIER, .x1 = 0.25f, .y1 = 0.1f, .x2 = 0.25f, .y2 = 1};

static const char *spaces(const char *text) {
  while (isspace((unsigned char)*text)) {
    text++;
  }
  return text;
}

static int read_number(const char **text, double *out) {
  const char *start = spaces(*text);
  char *end;
  double value = ascii_strtod(start, &end);
  if (start == end || !isfinite(value)) {
    return 0;
  }
  *out = value;
  *text = spaces(end);
  return 1;
}

int css_time_read(const char *text, double *out) {
  double value;
  const char *start = spaces(text);
  char *end;
  value = ascii_strtod(start, &end);
  if (start == end || !isfinite(value)) {
    return 0;
  }
  if (!strcmp(end, "s")) {
    value *= 1000;
  } else if (strcmp(end, "ms")) {
    return 0;
  }
  if (!isfinite(value)) {
    return 0;
  }
  *out = value;
  return 1;
}

int css_easing_read(const char *text, CssEasing *out) {
  static const struct {
    const char *name;
    CssEasing value;
  } keywords[] = {
      {"linear", {0}},
      {"ease",
       {.kind = CSS_EASE_BEZIER, .x1 = 0.25f, .y1 = 0.1f, .x2 = 0.25f, .y2 = 1}},
      {"ease-in", {.kind = CSS_EASE_BEZIER, .x1 = 0.42f, .x2 = 1, .y2 = 1}},
      {"ease-out", {.kind = CSS_EASE_BEZIER, .x2 = 0.58f, .y2 = 1}},
      {"ease-in-out", {.kind = CSS_EASE_BEZIER, .x1 = 0.42f, .x2 = 0.58f, .y2 = 1}},
      {"step-start", {.kind = CSS_EASE_STEPS, .steps = 1, .position = CSS_STEP_START}},
      {"step-end", {.kind = CSS_EASE_STEPS, .steps = 1}},
  };

  for (size_t i = 0; i < sizeof keywords / sizeof *keywords; i++) {
    if (!strcmp(text, keywords[i].name)) {
      *out = keywords[i].value;
      return 1;
    }
  }
  if (!strncmp(text, "cubic-bezier(", 13)) {
    const char *next = text + 13;
    double points[4];
    for (int i = 0; i < 4; i++) {
      if (!read_number(&next, &points[i]) || *next != (i == 3 ? ')' : ',')) {
        return 0;
      }
      next++;
    }
    if (*next || points[0] < 0 || points[0] > 1 || points[2] < 0 || points[2] > 1 ||
        !isfinite((float)points[1]) || !isfinite((float)points[3])) {
      return 0;
    }
    *out = (CssEasing){.kind = CSS_EASE_BEZIER,
                       .x1 = points[0],
                       .y1 = points[1],
                       .x2 = points[2],
                       .y2 = points[3]};
    return 1;
  }
  if (!strncmp(text, "steps(", 6)) {
    const char *next = text + 6;
    double count;
    if (!read_number(&next, &count) || count < 1 || count > UINT_MAX - 1 ||
        count != floor(count)) {
      return 0;
    }
    CssStepPosition position = CSS_STEP_END;
    if (*next == ',') {
      next = spaces(next + 1);
      const char *start = next;
      while (isalpha((unsigned char)*next) || *next == '-') {
        next++;
      }
      size_t length = (size_t)(next - start);
      if (length > 5 && !strncmp(start, "jump-", 5)) {
        start += 5;
        length -= 5;
      }
      if (length == 5 && !strncmp(start, "start", length)) {
        position = CSS_STEP_START;
      } else if (length == 4 && !strncmp(start, "none", length) && count > 1) {
        position = CSS_STEP_NONE;
      } else if (length == 4 && !strncmp(start, "both", length)) {
        position = CSS_STEP_BOTH;
      } else if (length != 3 || strncmp(start, "end", length)) {
        return 0;
      }
    }
    if (strcmp(spaces(next), ")")) {
      return 0;
    }
    *out = (CssEasing){
        .kind = CSS_EASE_STEPS, .steps = (unsigned)count, .position = position};
    return 1;
  }
  return 0;
}

static double bezier(double t, double a, double b) {
  double u = 1 - t;
  return t * (3 * u * (u * a + t * b) + t * t);
}

double css_easing_value(const CssEasing *ease, double progress, int before) {
  if (ease->kind == CSS_EASE_STEPS) {
    double scaled = progress * ease->steps;
    double step = floor(scaled);
    step += ease->position == CSS_STEP_START || ease->position == CSS_STEP_BOTH;
    if (before && scaled == floor(scaled)) {
      step--;
    }
    double jumps = (double)ease->steps + (ease->position == CSS_STEP_BOTH) -
                   (ease->position == CSS_STEP_NONE);
    return fmin(1, fmax(0, step / jumps));
  }
  if (ease->kind == CSS_EASE_LINEAR || progress <= 0 || progress >= 1) {
    return progress;
  }
  double lo = 0, hi = 1, parameter = progress;
  for (int i = 0; i < 20; i++) {
    double x = bezier(parameter, ease->x1, ease->x2);
    if (fabs(x - progress) < 1e-7) {
      break;
    }
    if (x < progress) {
      lo = parameter;
    } else {
      hi = parameter;
    }
    parameter = (lo + hi) / 2;
  }
  return bezier(parameter, ease->y1, ease->y2);
}

int css_animation_progress(const CssAnimationTiming *timing, double elapsed,
                           double *progress, int *before, int *running) {
  double active = elapsed - timing->delay;
  double span = timing->duration ? timing->duration * timing->iterations : 0;
  *running = active < span;
  *before = active < 0;
  double iteration = 0, fraction = 0;
  if (active < 0) {
    if (!(timing->fill & CSS_FILL_BACKWARDS)) {
      return 0;
    }
  } else if (active >= span) {
    if (!(timing->fill & CSS_FILL_FORWARDS)) {
      return 0;
    }
    if (isfinite(timing->iterations) && timing->iterations > 0) {
      iteration = ceil(timing->iterations) - 1;
      fraction = timing->iterations - iteration;
    }
  } else {
    double total = active / timing->duration;
    iteration = floor(total);
    fraction = total - iteration;
  }
  int odd = fmod(iteration, 2) == 1;
  int reversed = timing->direction == CSS_PLAY_REVERSE ||
                 (timing->direction == CSS_PLAY_ALTERNATE && odd) ||
                 (timing->direction == CSS_PLAY_ALTERNATE_REVERSE && !odd);
  *progress = reversed ? 1 - fraction : fraction;
  return 1;
}
