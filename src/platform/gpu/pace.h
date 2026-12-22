#ifndef ZIRAN_GPU_PACE_H
#define ZIRAN_GPU_PACE_H
#include "scene.h"

/* When a render thread draws. The scene of a frame is shown as soon as it
 * arrives. If it is late while views move, the last scene is shown again with
 * those views where they belong by then. All times are milliseconds of the frame
 * clock. Only the render thread uses this state. */
typedef struct {
  double interval; /* time between two display frames */
  double shown;    /* the frame the visible picture stands for */
  int ahead;       /* the visible picture was moved on by this thread */
  int held;        /* a late scene waits for the next display frame */
} GpuPace;

/* A new SCENE arrived. Returns whether to show it now. */
int gpu_pace_scene(GpuPace *, GpuScene *scene);
/* When to call gpu_pace_due, or 0 for not at all. */
double gpu_pace_next(const GpuPace *, const GpuScene *scene, const GpuHold *);
/* Move SCENE on to the display frame of NOW. Returns whether to show it. */
int gpu_pace_due(GpuPace *, GpuScene *scene, double now, const GpuHold *);
#endif
