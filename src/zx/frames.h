#ifndef ZIRAN_ZX_UI_FRAMES_H
#define ZIRAN_ZX_UI_FRAMES_H
#include "runtime.h"
#include "../bundle_internal.h"

typedef struct {
  int node, event, transition_types;
  int background; /* runs while the page is hidden */
  double next_at;
} ZxUiFrame;

typedef struct {
  ZxUiFrame *items;
  size_t count, capacity;
} ZxUiFrames;

void zx_frames_add(ZxUiFrames *, int node, int event);
void zx_frames_add_transition(ZxUiFrames *, int node, int event, int transition_types,
                              int background);
int zx_frames_background(const ZxUiFrames *, const Bundle *);
int zx_frames_pending(const ZxUiFrames *, const Bundle *);
int zx_frames_delay(const ZxUiFrames *, const Bundle *, double time, int unknown);

enum {
  ZX_FRAME_IDLE,
  ZX_FRAME_PAINT,
  ZX_FRAME_SCROLL,
  ZX_FRAME_LAYOUT,
  ZX_FRAME_REBUILD
};

int zx_frames_call(const ZxUiFrames *, Bundle *, ZxRuntime *, ZxValue events,
                   double time);
int zx_frames_call_with_types(const ZxUiFrames *, Bundle *, ZxRuntime *, ZxValue events,
                              double time, ZxValue *types_out);
double zx_frame_clock(void);
void zx_frames_dispose(ZxUiFrames *);
#endif
