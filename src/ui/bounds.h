#ifndef ZIRAN_UI_BOUNDS_H
#define ZIRAN_UI_BOUNDS_H
#include "../bundle_internal.h"

typedef struct { int x, y, width, height; } UiBox;
typedef struct {
    char *id;
    UiBox box;
    int found, read;
} UiMeasurement;
typedef struct {
    UiMeasurement *items;
    size_t count;
    int scroll;
} UiBounds;

void ui_bounds_begin(UiBounds *, int scroll);
int ui_bounds_read(UiBounds *, const char *id, UiBox *);
/* Resolve requested IDs after layout. True means a measured binding changed. */
int ui_bounds_commit(UiBounds *, const Bundle *, int scroll);
void ui_bounds_dispose(UiBounds *);
#endif
