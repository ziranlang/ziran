#include "motion.h"
#include "internal.h"
#include "numeric.h"
#include <limits.h>
#include <math.h>
#include <strings.h>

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
  if (!css_number_read(&start, out)) {
    return 0;
  }
  *text = spaces(start);
  return 1;
}

int css_time_read(const char *text, double *out) {
  const CssNumericContext context = {16, 16, 0, 0, 0};
  CssNumeric numeric;
  if (!css_numeric_read(text, &context, &numeric) || numeric.unit != CSS_NUM_SECONDS ||
      !isfinite(numeric.value * 1000)) {
    return 0;
  }
  *out = numeric.value * 1000;
  return 1;
}

typedef struct EasingPoints {
  struct EasingPoints *next;
  CssEasingPoint points[];
} EasingPoints;

static EasingPoints *easing_points;

void css_easing_reset(void) {
  while (easing_points) {
    EasingPoints *next = easing_points->next;
    free(easing_points);
    easing_points = next;
  }
}

static int linear_read(const char *text, CssEasing *out) {
  CssEasingPoint points[CSS_EASING_POINTS];
  CssEasing ease = {.kind = CSS_EASE_PIECEWISE};
  const char *next = text + 7;
  for (;;) {
    double output = 0, positions[2];
    unsigned inputs = 0;
    int has_output = 0;
    for (;;) {
      double value;
      if (!read_number(&next, &value)) {
        return 0;
      }
      if (*next == '%') {
        if (inputs == 2) {
          return 0;
        }
        positions[inputs++] = value / 100;
        next = spaces(next + 1);
      } else if (!has_output) {
        output = value;
        has_output = 1;
      } else {
        return 0;
      }
      if (*next == ',' || *next == ')') {
        break;
      }
    }
    if (!has_output || ease.count + (inputs ? inputs : 1) > CSS_EASING_POINTS) {
      return 0;
    }
    for (unsigned i = 0; i < (inputs ? inputs : 1); i++) {
      points[ease.count].input = inputs ? positions[i] : NAN;
      points[ease.count++].output = output;
    }
    if (*next++ == ')') {
      if (*spaces(next)) {
        return 0;
      }
      break;
    }
  }
  if (isnan(points[0].input)) {
    points[0].input = 0;
  }
  if (isnan(points[ease.count - 1].input)) {
    points[ease.count - 1].input = 1;
  }
  double largest = points[0].input;
  for (unsigned i = 1; i < ease.count; i++) {
    if (!isnan(points[i].input)) {
      largest = points[i].input = fmax(largest, points[i].input);
    }
  }
  for (unsigned first = 0; first + 1 < ease.count;) {
    unsigned last = first + 1;
    while (isnan(points[last].input)) {
      last++;
    }
    for (unsigned i = first + 1; i < last; i++) {
      points[i].input =
          points[first].input + (points[last].input - points[first].input) *
                                    (double)(i - first) / (last - first);
    }
    first = last;
  }
  EasingPoints *storage = malloc(sizeof(*storage) + ease.count * sizeof(*points));
  if (!storage) {
    fputs("css: cannot allocate easing points\n", stderr);
    exit(1);
  }
  memcpy(storage->points, points, ease.count * sizeof(*points));
  storage->next = easing_points;
  easing_points = storage;
  ease.points = storage->points;
  *out = ease;
  return 1;
}

int css_easing_read(const char *text, CssEasing *out) {
  text = spaces(text);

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
    size_t length = strlen(keywords[i].name);
    if (!strncasecmp(text, keywords[i].name, length) && !*spaces(text + length)) {
      *out = keywords[i].value;
      return 1;
    }
  }
  if (!strncasecmp(text, "linear(", 7)) {
    return linear_read(text, out);
  }
  if (!strncasecmp(text, "cubic-bezier(", 13)) {
    const char *next = text + 13;
    double points[4];
    for (int i = 0; i < 4; i++) {
      if (!read_number(&next, &points[i]) || *next != (i == 3 ? ')' : ',')) {
        return 0;
      }
      next++;
    }
    if (*spaces(next) || points[0] < 0 || points[0] > 1 || points[2] < 0 ||
        points[2] > 1 || !isfinite((float)points[1]) || !isfinite((float)points[3])) {
      return 0;
    }
    *out = (CssEasing){.kind = CSS_EASE_BEZIER,
                       .x1 = points[0],
                       .y1 = points[1],
                       .x2 = points[2],
                       .y2 = points[3]};
    return 1;
  }
  if (!strncasecmp(text, "steps(", 6)) {
    const char *next = spaces(text + 6);
    CssLexeme count_token;
    css_token_next(&next, &count_token);
    double count = count_token.number;
    if (count_token.kind != CSS_TOKEN_NUMBER || !count_token.integer || count < 1 ||
        count > UINT_MAX - 1) {
      return 0;
    }
    next = spaces(next);
    CssStepPosition position = CSS_STEP_END;
    if (*next == ',') {
      next = spaces(next + 1);
      const char *start = next;
      while (isalpha((unsigned char)*next) || *next == '-') {
        next++;
      }
      size_t length = (size_t)(next - start);
      if (length > 5 && !strncasecmp(start, "jump-", 5)) {
        start += 5;
        length -= 5;
      }
      if (length == 5 && !strncasecmp(start, "start", length)) {
        position = CSS_STEP_START;
      } else if (length == 4 && !strncasecmp(start, "none", length) && count > 1) {
        position = CSS_STEP_NONE;
      } else if (length == 4 && !strncasecmp(start, "both", length)) {
        position = CSS_STEP_BOTH;
      } else if (length != 3 || strncasecmp(start, "end", length)) {
        return 0;
      }
    }
    next = spaces(next);
    if (*next != ')' || *spaces(next + 1)) {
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
  if (ease->kind == CSS_EASE_PIECEWISE) {
    if (ease->count == 1 || (before && progress == ease->points[0].input)) {
      return ease->points[0].output;
    }
    unsigned after = 0;
    while (after < ease->count && ease->points[after].input <= progress) {
      after++;
    }
    if (after && ease->points[after - 1].input == progress) {
      return ease->points[after - 1].output;
    }
    unsigned left = after ? after - 1 : 0;
    unsigned right = after < ease->count ? after : ease->count - 1;
    if (left == right) {
      if (after) {
        left--;
      } else {
        right++;
      }
    }
    double span = ease->points[right].input - ease->points[left].input;
    if (!span) {
      return ease->points[after ? right : left].output;
    }
    return ease->points[left].output +
           (ease->points[right].output - ease->points[left].output) *
               ((progress - ease->points[left].input) / span);
  }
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
