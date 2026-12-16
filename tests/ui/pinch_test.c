#include "../../src/ui/pinch.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
  UiPinch s = {0};
  double a[] = {7, 10, 20, 42, 110, 20};
  UiPinchEvent e = ui_pinch_update(&s, a, 2, 1, 0);
  assert(e.phase == 1 && e.scale == 1 && e.x == 60);
  double b[] = {42, 160, 30, 7, -40, 30, 55, 999, 999};
  e = ui_pinch_update(&s, b, 3, 0, 1);
  assert(e.phase == 2 && e.scale == 2 && e.x == 60 && e.y == 30 && e.dy == 10);
  e = ui_pinch_update(&s, b, 3, 2, 2);
  assert(e.phase == 2 && s.active);
  e = ui_pinch_update(&s, b, 3, 0, 2);
  assert(e.phase == 3 && !s.active && e.scale == 2);
  e = ui_pinch_update(&s, a, 2, 1, 0);
  assert(e.phase == 1);
  e = ui_pinch_update(&s, a, 2, 0, 3);
  assert(e.phase == 4 && !s.active);
  a[4] = a[1];
  a[5] = a[2];
  assert(!ui_pinch_update(&s, a, 2, 0, 0).phase);
  a[4] = NAN;
  assert(!ui_pinch_update(&s, a, 2, 0, 0).phase);
  assert(!ui_pinch_update(&s, a, 33, 0, 0).phase);
  puts("pinch identities, midpoint, scale, third contact, end, cancel, coincident and "
       "invalid bounds passed");
}
