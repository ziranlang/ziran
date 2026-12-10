#ifndef ZIRAN_UI_BOUNDS_H
#define ZIRAN_UI_BOUNDS_H
#include "../bundle_internal.h"
#include <stdint.h>

typedef struct {
  int x, y, width, height;
} UiBox;

typedef struct {
  char *id;
  UiBox box;
  uint32_t hash;
  int found, read, seen;
} UiMeasurement;

typedef struct {
  UiMeasurement *items;
  size_t count, capacity;
  size_t *index;
  size_t index_capacity;
  int scroll;
} UiBounds;

void ui_bounds_begin(UiBounds *, int scroll);
int ui_bounds_read(UiBounds *, const char *id, UiBox *);
/* Resolve requested IDs after layout. True means a measured binding changed. */
int ui_bounds_commit(UiBounds *, const Bundle *, int scroll);
void ui_bounds_dispose(UiBounds *);
#endif
