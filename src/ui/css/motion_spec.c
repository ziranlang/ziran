#include "motion.h"
#include "internal.h"
#include <math.h>
#include <strings.h>

typedef enum {
  TRANSITION_PROPERTY,
  TRANSITION_DURATION,
  TRANSITION_DELAY,
  TRANSITION_EASE,
  ANIMATION_NAME,
  ANIMATION_DURATION,
  ANIMATION_DELAY,
  ANIMATION_EASE,
  ANIMATION_COUNT,
  ANIMATION_DIRECTION,
  ANIMATION_FILL,
  ANIMATION_STATE,
  MOTION_FIELDS
} MotionField;

static const char *const names[MOTION_FIELDS] = {
    "transition-property",
    "transition-duration",
    "transition-delay",
    "transition-timing-function",
    "animation-name",
    "animation-duration",
    "animation-delay",
    "animation-timing-function",
    "animation-iteration-count",
    "animation-direction",
    "animation-fill-mode",
    "animation-play-state",
};

typedef struct {
  union {
    double number;
    CssEasing easing;
    uint64_t properties;
    unsigned option;
    char *name;
  } value;
} MotionItem;

typedef struct MotionList {
  struct MotionList *next;
  char *source, *scope;
  MotionField field;
  size_t count;
  MotionItem items[];
} MotionList;

struct CssMotionSpec {
  CssMotionSpec *next;
  const MotionList *fields[MOTION_FIELDS];
};

static MotionList *lists;
static CssMotionSpec *specs;

static const char *const direction_options[] = {"normal", "reverse", "alternate",
                                                "alternate-reverse"};
static const char *const fill_options[] = {"none", "backwards", "forwards", "both"};
static const char *const state_options[] = {"running", "paused"};

static char *copy(const char *text) {
  char *result = strdup(text);
  if (!result) {
    fputs("css: cannot allocate motion declaration\n", stderr);
    exit(1);
  }
  return result;
}

/* Spaces and commas inside timing functions and quoted custom identifiers
 * belong to the current token. */
static char *delimiter(char *text, int whitespace) {
  int level = 0;
  char quote = 0;
  for (; *text; text++) {
    char c = *text;
    if (c == '\\' && text[1]) {
      text++;
    } else if (quote) {
      if (c == quote) {
        quote = 0;
      }
    } else if (c == '\'' || c == '"') {
      quote = c;
    } else if (c == '(') {
      level++;
    } else if (c == ')') {
      level--;
    } else if (!level && (c == ',' || (whitespace && isspace((unsigned char)c)))) {
      break;
    }
  }
  return text;
}

static int option(const char *text, const char *const *options, size_t length,
                  unsigned *out) {
  for (size_t i = 0; i < length; i++) {
    if (!strcasecmp(text, options[i])) {
      *out = (unsigned)i;
      return 1;
    }
  }
  return 0;
}

static int identifier(const char *text, int quoted) {
  size_t length = strlen(text);
  if (quoted && length >= 2 && (*text == '\'' || *text == '"')) {
    return text[length - 1] == *text;
  }
  if (!length || isdigit((unsigned char)*text) ||
      (*text == '-' && isdigit((unsigned char)text[1]))) {
    return 0;
  }
  for (; *text; text++) {
    unsigned char c = (unsigned char)*text;
    if (!isalnum(c) && c != '-' && c != '_' && c < 128) {
      return 0;
    }
  }
  return 1;
}

static int read_item(MotionField field, const char *text, MotionItem *item) {
  switch (field) {
  case TRANSITION_PROPERTY:
    item->value.properties = css_motion_properties(text);
    return identifier(text, 0);
  case ANIMATION_NAME:
    return identifier(text, 1);
  case TRANSITION_DURATION:
  case ANIMATION_DURATION:
    return css_time_read(text, &item->value.number) && item->value.number >= 0;
  case TRANSITION_DELAY:
  case ANIMATION_DELAY:
    return css_time_read(text, &item->value.number);
  case TRANSITION_EASE:
  case ANIMATION_EASE:
    return css_easing_read(text, &item->value.easing);
  case ANIMATION_COUNT: {
    if (!strcasecmp(text, "infinite")) {
      item->value.number = INFINITY;
      return 1;
    }
    char *end;
    item->value.number = ascii_strtod(text, &end);
    return end != text && !*end && isfinite(item->value.number) &&
           item->value.number >= 0;
  }
  case ANIMATION_DIRECTION:
    return option(text, direction_options, 4, &item->value.option);
  case ANIMATION_FILL:
    return option(text, fill_options, 4, &item->value.option);
  case ANIMATION_STATE:
    return option(text, state_options, 2, &item->value.option);
  case MOTION_FIELDS:
    return 0;
  }
  return 0;
}

static void release_list(MotionList *list) {
  if (list->field == ANIMATION_NAME) {
    for (size_t i = 0; i < list->count; i++) {
      free(list->items[i].value.name);
    }
  }
  free(list->source);
  free(list->scope);
  free(list);
}

static const MotionList *parse_list(MotionField field, const char *text,
                                    const char *scope) {
  for (MotionList *list = lists; list; list = list->next) {
    if (list->field == field && !strcmp(list->source, text) &&
        !strcmp(list->scope, scope)) {
      return list;
    }
  }
  char buffer[512];
  snprintf(buffer, sizeof buffer, "%s", text);
  size_t count = 1;
  for (char *next = delimiter(buffer, 0); *next; next = delimiter(next + 1, 0)) {
    count++;
  }
  MotionList *list = calloc(1, sizeof *list + count * sizeof *list->items);
  if (!list) {
    fputs("css: cannot allocate motion list\n", stderr);
    exit(1);
  }
  list->field = field;
  for (char *token = buffer; token;) {
    char *end = delimiter(token, 0);
    char *next = *end ? end + 1 : NULL;
    *end = 0;
    char *value = trim(token);
    MotionItem *item = &list->items[list->count];
    if (!read_item(field, value, item)) {
      release_list(list);
      return NULL;
    }
    if (field == ANIMATION_NAME) {
      if (*value == '\'' || *value == '"') {
        value[strlen(value) - 1] = 0;
        item->value.name = copy(value + 1);
      } else if (strcasecmp(value, "none")) {
        item->value.name = copy(value);
      }
    }
    list->count++;
    token = next;
  }
  list->source = copy(text);
  list->scope = copy(scope);
  list->next = lists;
  lists = list;
  return list;
}

static const CssMotionSpec *intern(CssMotionSpec *candidate) {
  for (CssMotionSpec *spec = specs; spec; spec = spec->next) {
    if (!memcmp(spec->fields, candidate->fields, sizeof spec->fields)) {
      return spec;
    }
  }
  CssMotionSpec *spec = malloc(sizeof *spec);
  if (!spec) {
    fputs("css: cannot allocate motion style\n", stderr);
    exit(1);
  }
  *spec = *candidate;
  spec->next = specs;
  specs = spec;
  return spec;
}

static int shorthand(int animation, const char *source, const char *scope,
                     CssMotionSpec *spec) {
  static const char *const defaults[MOTION_FIELDS] = {
      "all", "0s",   "0s", "ease",   "none", "0s",
      "0s",  "ease", "1",  "normal", "none", "running",
  };
  static const MotionField transition_order[] = {
      TRANSITION_DURATION,
      TRANSITION_DELAY,
      TRANSITION_EASE,
      TRANSITION_PROPERTY,
  };
  static const MotionField animation_order[] = {
      ANIMATION_DURATION,  ANIMATION_DELAY, ANIMATION_EASE,  ANIMATION_COUNT,
      ANIMATION_DIRECTION, ANIMATION_FILL,  ANIMATION_STATE, ANIMATION_NAME,
  };
  MotionField first = animation ? ANIMATION_NAME : TRANSITION_PROPERTY;
  MotionField last = animation ? MOTION_FIELDS : ANIMATION_NAME;
  const MotionField *order = animation ? animation_order : transition_order;
  char text[512], fields[MOTION_FIELDS][512] = {{0}};
  snprintf(text, sizeof text, "%s", source);
  for (char *track = text; track;) {
    char *end = delimiter(track, 0);
    char *next = *end ? end + 1 : NULL;
    *end = 0;
    char *token = trim(track);
    if (!*token) {
      return 0;
    }
    const char *values[MOTION_FIELDS] = {0};
    while (*token) {
      end = delimiter(token, 1);
      char *tail = *end ? end + 1 : end;
      *end = 0;
      MotionField field = MOTION_FIELDS;
      MotionItem item;
      for (int i = 0; i < (int)last - (int)first; i++) {
        MotionField key = order[i];
        if (!values[key] && read_item(key, token, &item)) {
          if (key == first + 2 && !values[first + 1]) {
            return 0;
          }
          field = key;
          break;
        }
      }
      if (field == MOTION_FIELDS) {
        return 0;
      }
      values[field] = token;
      token = trim(tail);
    }
    for (MotionField field = first; field < last; field++) {
      const char *value = values[field] ? values[field] : defaults[field];
      size_t length = strlen(fields[field]);
      int written = snprintf(fields[field] + length, sizeof fields[field] - length,
                             "%s%s", length ? "," : "", value);
      if (written < 0 || (size_t)written >= sizeof fields[field] - length) {
        return 0;
      }
    }
    track = next;
  }
  for (MotionField field = first; field < last; field++) {
    spec->fields[field] =
        parse_list(field, fields[field], field == ANIMATION_NAME ? scope : "");
  }
  return 1;
}

int css_motion_declaration(const char *name, const char *text, const char *scope,
                           const CssMotionSpec **current) {
  int transition = !strcasecmp(name, "transition"),
      animation = !strcasecmp(name, "animation");
  MotionField field = 0;
  while (field < MOTION_FIELDS && strcasecmp(name, names[field])) {
    field++;
  }
  if (!transition && !animation && field == MOTION_FIELDS) {
    return 0;
  }
  CssMotionSpec spec = {0};
  if (*current) {
    spec = **current;
  }
  scope = scope ? scope : "";
  if (!strcasecmp(text, "initial") || !strcasecmp(text, "unset")) {
    MotionField first = transition  ? TRANSITION_PROPERTY
                        : animation ? ANIMATION_NAME
                                    : field;
    MotionField last = transition  ? ANIMATION_NAME
                       : animation ? MOTION_FIELDS
                                   : field + 1;
    for (MotionField i = first; i < last; i++) {
      spec.fields[i] = NULL;
    }
  } else if (transition || animation) {
    if (!shorthand(animation, text, scope, &spec)) {
      return 1;
    }
  } else {
    const MotionList *list =
        parse_list(field, text, field == ANIMATION_NAME ? scope : "");
    if (!list) {
      return 1;
    }
    spec.fields[field] = list;
  }
  *current = intern(&spec);
  return 1;
}

void css_motion_reset(void) {
  while (specs) {
    CssMotionSpec *next = specs->next;
    free(specs);
    specs = next;
  }
  while (lists) {
    MotionList *next = lists->next;
    release_list(lists);
    lists = next;
  }
  css_easing_reset();
}

static const MotionItem *item(const CssMotionSpec *spec, MotionField field, size_t i) {
  const MotionList *list = spec->fields[field];
  return list ? &list->items[i % list->count] : NULL;
}

int css_motion_transition(const CssMotionSpec *spec, unsigned property,
                          CssTransition *out) {
  if (!spec ||
      (!spec->fields[TRANSITION_DURATION] && !spec->fields[TRANSITION_DELAY])) {
    return 0;
  }
  size_t index = 0;
  const MotionList *list = spec->fields[TRANSITION_PROPERTY];
  if (list) {
    for (index = list->count; index > 0; index--) {
      if (list->items[index - 1].value.properties & (UINT64_C(1) << property)) {
        break;
      }
    }
    if (!index) {
      return 0;
    }
    index--;
  }
  const MotionItem *duration = item(spec, TRANSITION_DURATION, index);
  const MotionItem *delay = item(spec, TRANSITION_DELAY, index);
  const MotionItem *ease = item(spec, TRANSITION_EASE, index);
  *out = (CssTransition){duration ? duration->value.number : 0,
                         delay ? delay->value.number : 0,
                         ease ? ease->value.easing : css_ease};
  return out->duration + out->delay > 0;
}

size_t css_motion_animations(const CssMotionSpec *spec) {
  const MotionList *list = spec ? spec->fields[ANIMATION_NAME] : NULL;
  return list ? list->count : 0;
}

CssAnimation css_motion_animation(const CssMotionSpec *spec, size_t i) {
  const MotionItem *duration = item(spec, ANIMATION_DURATION, i);
  const MotionItem *delay = item(spec, ANIMATION_DELAY, i);
  const MotionItem *ease = item(spec, ANIMATION_EASE, i);
  const MotionItem *count = item(spec, ANIMATION_COUNT, i);
  const MotionItem *direction = item(spec, ANIMATION_DIRECTION, i);
  const MotionItem *fill = item(spec, ANIMATION_FILL, i);
  const MotionItem *state = item(spec, ANIMATION_STATE, i);
  return (CssAnimation){
      .name = item(spec, ANIMATION_NAME, i)->value.name,
      .scope = spec->fields[ANIMATION_NAME]->scope,
      .timing = {duration ? duration->value.number : 0, delay ? delay->value.number : 0,
                 count ? count->value.number : 1,
                 direction ? direction->value.option : 0,
                 fill ? fill->value.option : 0},
      .easing = ease ? ease->value.easing : css_ease,
      .paused = state && state->value.option,
  };
}

int css_motion_keyframe_easing(const CssMotionSpec *spec, CssEasing *out) {
  const MotionItem *ease = spec ? item(spec, ANIMATION_EASE, 0) : NULL;
  if (!ease) {
    return 0;
  }
  *out = ease->value.easing;
  return 1;
}
