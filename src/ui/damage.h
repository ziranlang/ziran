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
  int picture;
  AppClip editor;
  AppGlow glow[2];
  AppScrollbar bar[APP_SCROLLBARS];
  AppStretch stretch;
  AppFade fade[APP_FADES];
  unsigned long background;
  uint64_t fonts;
  int capacity, space_capacity, position_capacity;
  UiPaintState *paints, *pending;
  /* Enclosing transform groups while one scene is measured. */
  struct TransformSpace *spaces;
  /* Reuse the opacity stack as a lookup table when paint order changes. */
  int32_t *positions;
} UiDamage;

/* Updates retained paint state and returns the exact enclosing damage box. */
int ui_damage_update(UiDamage *, const App *, AppClip *);
void ui_damage_scroll(UiDamage *, int dy);
void ui_damage_dispose(UiDamage *);
int ui_paint_intersects(const UiDamage *, int, const AppClip *);
#endif
