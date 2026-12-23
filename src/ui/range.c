#include "range.h"
#include "../numeric_text.h"
#include "select.h"
#include "layout/internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int range_kind(const Node *n) {
  return select_tag(n, "input") && !strcasecmp(select_string(n, SEM_TYPE), "range");
}

void range_begin(RangeState *state) {
  for (size_t i = 0; i < state->count; i++) {
    state->values[i].seen = 0;
  }
}

void range_end(RangeState *state) {
  size_t kept = 0;
  for (size_t i = 0; i < state->count; i++) {
    RangeValue value = state->values[i];
    if (value.seen) {
      state->values[kept++] = value;
    } else {
      free(value.id);
    }
  }
  state->count = kept;
}

static const char *numeric(const Node *n, int key, char buffer[32]) {
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == key) {
      const SemAttr *a = &n->sem[i];
      if (a->type == SEM_STRING) {
        return a->str;
      }
      if (a->type == SEM_INT) {
        snprintf(buffer, 32, "%d", a->int_value);
        return buffer;
      }
    }
  }
  return "";
}

void range_prepare(RangeState *state, Node *n, const char *initial, int controlled) {
  char min[32], max[32], step[32], value[32];
  const char *raw = numeric(n, SEM_VALUE, value);
  RangeModel model =
      range_model(numeric(n, SEM_MIN, min), numeric(n, SEM_MAX, max),
                  numeric(n, SEM_STEP, step), initial, controlled ? raw : initial);
  const char *id = select_string(n, SEM_ID);
  size_t at = 0;
  while (at < state->count && strcmp(state->values[at].id, id)) {
    at++;
  }
  if (at == state->count) {
    RangeValue *values = realloc(state->values, (at + 1) * sizeof *values);
    if (!values) {
      bundle_fatal("cannot allocate range state");
    }
    state->values = values;
    values[at] = (RangeValue){.id = strdup(id), .value = model.value};
    if (!values[at].id) {
      bundle_fatal("cannot allocate range ID");
    }
    state->count++;
  }
  RangeValue *entry = &state->values[at];
  entry->seen = 1;
  if (!controlled) {
    model.value = range_clamp(&model, entry->value);
  }
  entry->value = model.value;
  n->range = malloc(sizeof model);
  if (!n->range) {
    bundle_fatal("cannot allocate range model");
  }
  *n->range = model;
  /* Publish the sanitized value to accessibility as well as the painter. */
  SemAttr *attribute = NULL;
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == SEM_VALUE) {
      attribute = &n->sem[i];
    }
  }
  if (!attribute) {
    if (n->nsem == BUNDLE_MAX_SEM) {
      bundle_fatal("too many range attributes");
    }
    attribute = &n->sem[n->nsem++];
  } else if (attribute->type == SEM_STRING) {
    free((void *)attribute->str);
  }
  char formatted[32];
  ascii_shortest_double(model.value, formatted, sizeof formatted);
  *attribute =
      (SemAttr){.key = SEM_VALUE, .type = SEM_STRING, .str = strdup(formatted)};
  if (!attribute->str) {
    bundle_fatal("cannot allocate range value");
  }
}

void range_store(RangeState *state, const Node *n, double value) {
  const char *id = select_string(n, SEM_ID);
  for (size_t i = 0; i < state->count; i++) {
    if (!strcmp(state->values[i].id, id)) {
      state->values[i].value = value;
      return;
    }
  }
}

static int thumb(const Node *n) {
  int size = 20;
  if (size > n->w) {
    size = n->w;
  }
  if (size > n->h) {
    size = n->h;
  }
  return size > 0 ? size : 0;
}

double range_pointer(const Node *n, int x) {
  int size = thumb(n), span = n->w - size;
  long double fraction = span > 0 ? ((long double)x - n->x - size / 2) / span : 0;
  if (fraction < 0) {
    fraction = 0;
  }
  if (fraction > 1) {
    fraction = 1;
  }
  return range_clamp(
      n->range, (double)((1 - fraction) * n->range->min + fraction * n->range->max));
}

int range_key(const Node *n, unsigned long key, double *value) {
  if (!n->range) {
    return 0;
  }
  const RangeModel *r = n->range;
  long double page = (long double)r->max / 10 - (long double)r->min / 10;
  long double increment = r->any ? (long double)r->max / 100 - (long double)r->min / 100
                                 : r->step,
              next = r->value;
  if (key == 0xff50) {
    next = r->min;
  } else if (key == 0xff57) {
    next = r->max;
  } else if (key == 0xff51 || key == 0xff54) {
    next -= increment;
  } else if (key == 0xff53 || key == 0xff52) {
    next += increment;
  } else if (key == 0xff55) {
    next += fmaxl(increment, page);
  } else if (key == 0xff56) {
    next -= fmaxl(increment, page);
  } else {
    return 0;
  }
  if (next < r->min) {
    next = r->min;
  }
  if (next > r->max) {
    next = r->max;
  }
  *value = range_clamp(r, (double)next);
  return 1;
}

static void rectangle(Bundle *b, int x, int y, int w, int h, unsigned long color,
                      int radius) {
  if (w <= 0 || h <= 0) {
    return;
  }
  if (b->scene.nrect == MAX_RECT || b->scene.npaint == MAX_PAINT) {
    bundle_fatal("too many range rectangles");
  }
  app_room(&b->scene, APP_ROOM_RECT, b->scene.nrect + 1);
  app_room(&b->scene, APP_ROOM_PAINT, b->scene.npaint + 1);
  int at = b->scene.nrect++;
  b->scene.rect[at] =
      (AppRect){.x = x, .y = y, .w = w, .h = h, .color = color, .radius = radius};
  b->scene.paint[b->scene.npaint++] = (AppPaint){.kind = PaintRect, .index = at};
}

static void themed(Bundle *b, int x, int y, int w, int h, unsigned kind, unsigned state,
                   const Style *style) {
  const int at = b->scene.nrect;
  rectangle(b, x, y, w, h, 0, 0);
  if (b->scene.nrect > at) {
    b->scene.rect[at].appearance = layout_appearance(style, kind, state);
  }
}

void range_paint(Bundle *b, Node *n, int x, int y, int w, int h, unsigned long color) {
  n->x = x;
  n->y = y;
  n->w = w;
  n->h = h;
  Style *style = &b->style[n->style_id];
  const RangeModel *r = n->range;
  if (!r) {
    bundle_fatal("range controls require the checked ZX UI host");
  }
  unsigned long accent = (style->flags & STYLE_ACCENT) ? style->accent : color;
  unsigned long track =
      (style->flags & STYLE_BORDER_COLOR) ? style->border_color : 0xcccccc;
  int size = thumb(n), span = w - size, thickness = h < 4 ? h : 4;
  long double extent = (long double)r->max - r->min;
  long double ratio =
      r->max > r->min
          ? (isfinite(extent) ? ((long double)r->value - r->min) / extent
                              : ((long double)r->value / 2 - (long double)r->min / 2) /
                                    ((long double)r->max / 2 - (long double)r->min / 2))
          : 0;
  int position = (int)lroundl(ratio * span);
  if (style->native_appearance && app_theme_parts) {
    const unsigned state = n->control_state;
    const int middle = y + (h - size) / 2, room = 2; /* for the knob's shadow */
    themed(b, x + size / 2, middle, span, size, AppNativeRangeTrack, state, style);
    themed(b, x + size / 2, middle, position, size, AppNativeRangeFill, state, style);
    themed(b, x + position - room, middle - room, size + 2 * room, size + 2 * room,
           AppNativeRangeKnob, state, style);
  } else {
    rectangle(b, x + size / 2, y + (h - thickness) / 2, span, thickness, track, 2);
    rectangle(b, x + size / 2, y + (h - thickness) / 2, position, thickness, accent, 2);
    rectangle(b, x + position, y + (h - size) / 2, size, size, accent, size / 2);
  }
  if (b->scene.nbutton == MAX_BUTTON) {
    bundle_fatal("too many range controls");
  }
  app_room(&b->scene, APP_ROOM_BUTTON, b->scene.nbutton + 1);
  b->scene.button[b->scene.nbutton++] = (AppButton){
      .owner = b, .x = x, .y = y, .w = w, .h = h, .arg = (int)(n - b->node), .kind = 8};
}

void range_dispose(RangeState *state) {
  for (size_t i = 0; i < state->count; i++) {
    free(state->values[i].id);
  }
  free(state->values);
  *state = (RangeState){0};
}
