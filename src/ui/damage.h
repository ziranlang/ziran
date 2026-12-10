#ifndef ZIRAN_UI_DAMAGE_H
#define ZIRAN_UI_DAMAGE_H
#include "../app.h"
#include <stdint.h>

typedef struct {
  uint64_t content;
  AppClip box;
  int edge, kind, index;
} UiPaintState;

typedef struct {
  int valid, width, height, count;
  AppClip editor;
  unsigned long background;
  uint64_t fonts;
  UiPaintState paints[MAX_PAINT];
} UiDamage;

/* Updates retained paint state and returns the exact enclosing damage box. */
int ui_damage_update(UiDamage *, const App *, AppClip *);
void ui_damage_scroll(UiDamage *, int dy);
int ui_paint_intersects(const UiDamage *, int, const AppClip *);
#endif
