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
  int capacity, space_capacity;
  UiPaintState *paints, *pending;
  /* Enclosing transform groups while one scene is measured. */
  struct TransformSpace *spaces;
  /* Reuse the opacity stack as a lookup table when paint order changes. */
  int16_t positions[MAX_PAINT_ITEMS + 1];
} UiDamage;

/* Updates retained paint state and returns the exact enclosing damage box. */
int ui_damage_update(UiDamage *, const App *, AppClip *);
void ui_damage_scroll(UiDamage *, int dy);
void ui_damage_dispose(UiDamage *);
int ui_paint_intersects(const UiDamage *, int, const AppClip *);
#endif
