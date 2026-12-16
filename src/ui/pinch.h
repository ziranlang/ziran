/* Shared bounded C99 recognizer. Input: down=0, move=1, up=2, cancel=3.
 * Up snapshots include the departing contact at changed. */
#ifndef ZIRAN_UI_PINCH_H
#define ZIRAN_UI_PINCH_H
#include <math.h>

typedef struct {
  double ids[2], distance, x, y, scale;
  int active;
} UiPinch;

typedef struct {
  int phase;
  double x, y, scale, dx, dy;
} UiPinchEvent;

static UiPinchEvent ui_pinch_update(UiPinch *s, const double *p, int count, int changed,
                                    int phase) {
  UiPinchEvent e = {0};
  if (!p || count < 1 || count > 32 || changed < 0 || changed >= count || phase < 0 ||
      phase > 3) {
    return e;
  }
  for (int i = 0; i < count * 3; i++) {
    if (!isfinite(p[i])) {
      return e;
    }
  }
  int pair[2] = {-1, -1};
  if (s->active) {
    for (int i = 0; i < count; i++) {
      for (int j = 0; j < 2; j++) {
        if (p[3 * i] == s->ids[j]) {
          pair[j] = i;
        }
      }
    }
    if (phase == 3 || pair[0] < 0 || pair[1] < 0 ||
        (phase == 2 && (pair[0] == changed || pair[1] == changed))) {
      e = (UiPinchEvent){phase == 3 ? 4 : 3, s->x, s->y, s->scale, 0, 0};
      s->active = 0;
      return e;
    }
  } else {
    if (phase == 3) {
      return e;
    }
    for (int i = 0; i < count; i++) {
      if (phase == 2 && i == changed) {
        continue;
      }
      if (pair[0] < 0) {
        pair[0] = i;
      } else {
        pair[1] = i;
        break;
      }
    }
    if (pair[1] < 0) {
      return e;
    }
  }
  const double *a = p + 3 * pair[0], *b = p + 3 * pair[1];
  double distance = hypot(a[1] - b[1], a[2] - b[2]), x = (a[1] + b[1]) * 0.5,
         y = (a[2] + b[2]) * 0.5;
  if (!isfinite(distance) || !isfinite(x) || !isfinite(y)) {
    return e;
  }
  if (!s->active) {
    if (distance < 1) {
      return e;
    }
    s->ids[0] = a[0];
    s->ids[1] = b[0];
    s->distance = distance;
    s->x = x;
    s->y = y;
    s->scale = 1;
    s->active = 1;
    return (UiPinchEvent){1, x, y, 1, 0, 0};
  }
  double scale = fmax(0.01, fmin(100, distance / s->distance));
  e = (UiPinchEvent){2, x, y, scale, x - s->x, y - s->y};
  s->x = x;
  s->y = y;
  s->scale = scale;
  return e;
}
#endif
