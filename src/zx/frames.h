#ifndef ZIRAN_ZX_UI_FRAMES_H
#define ZIRAN_ZX_UI_FRAMES_H
#include "runtime.h"
#include "../bundle_internal.h"

typedef struct {
  int node, event;
} ZxUiFrame;

typedef struct {
  ZxUiFrame *items;
  size_t count, capacity;
} ZxUiFrames;

void zx_frames_add(ZxUiFrames *, int node, int event);
int zx_frames_pending(const ZxUiFrames *, const Bundle *);

enum {
  ZX_FRAME_IDLE,
  ZX_FRAME_PAINT,
  ZX_FRAME_SCROLL,
  ZX_FRAME_LAYOUT,
  ZX_FRAME_REBUILD
};

int zx_frames_call(const ZxUiFrames *, Bundle *, ZxRuntime *, ZxValue events,
                   double time);
double zx_frame_clock(void);
void zx_frames_dispose(ZxUiFrames *);
#endif
