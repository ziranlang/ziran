#ifndef ZIRAN_ZX_UI_FRAMES_H
#define ZIRAN_ZX_UI_FRAMES_H
#include "runtime.h"
#include "../bundle_internal.h"

typedef struct {
  int node, event, transition_types;
  int background; /* runs while the page is hidden */
  int tells;      /* returns true whenever its page has to be built again */
  double next_at;
} ZxUiFrame;

typedef struct {
  ZxUiFrame *items;
  size_t count, capacity;
} ZxUiFrames;

void zx_frames_add(ZxUiFrames *, int node, int event);
void zx_frames_add_transition(ZxUiFrames *, int node, int event, int transition_types,
                              int background);
/* Whether a callback that tells of every change speaks for the whole page. */
int zx_frames_tell(const ZxUiFrames *, const Bundle *);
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

/* What the callbacks asked for besides an update. The caller roots both values. */
typedef struct {
  ZxValue types;   /* transition types of the callbacks that changed something */
  ZxValue prepare; /* builds a page ahead of its first visit, see zx_ui_build_ahead() */
} ZxFrameRequests;

int zx_frames_call_with_types(const ZxUiFrames *, Bundle *, ZxRuntime *, ZxValue events,
                              double time, ZxFrameRequests *);
double zx_frame_clock(void);
void zx_ui_frame_interval(double milliseconds);
/* The display's compositor finished taking the UI's picture at TIME, of the frame
 * clock. The frames to come keep that cadence, one interval apart. */
void zx_ui_frame_phase(double time);
void zx_ui_frame_span(const char *phase, double start);
void zx_frames_dispose(ZxUiFrames *);
#endif
