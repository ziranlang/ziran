#ifndef ZIRAN_GPU_PACE_H
#define ZIRAN_GPU_PACE_H
#include "scene.h"

/* When a render thread draws. The scene of a frame is shown as soon as it
 * arrives. If it is late while views move, the last scene is shown again with
 * those views where they belong by then. All times are milliseconds of the frame
 * clock. Only the render thread uses this state. */
typedef struct {
  double interval;     /* time between two display frames */
  double shown;        /* the frame the visible picture stands for */
  int ahead;           /* the visible picture was moved on by this thread */
  int gesture, offset; /* list position last advanced by this thread */
  int held;            /* a late scene waits for the next display frame */
} GpuPace;

/* A new SCENE arrived. Returns whether to show it now. */
int gpu_pace_scene(GpuPace *, GpuScene *scene, const GpuHold *);
/* When to call gpu_pace_due, or 0 for not at all. */
double gpu_pace_next(const GpuPace *, const GpuScene *scene, const GpuHold *);
/* Move SCENE on to the display frame of NOW. Returns whether to show it. */
int gpu_pace_due(GpuPace *, GpuScene *scene, double now, const GpuHold *);

/* The pictures the GPU still works on. Handing over a picture returns before it
 * is drawn, so a slow GPU would collect them and show each scene late. */
typedef struct {
  /* Whether the GPU finished PICTURE, after waiting up to WAIT milliseconds. */
  int (*done)(void *picture, double wait);
  void (*drop)(void *picture);
  double (*clock)(void);
  void *pictures[2];
  double times[2];
  int count;
  int behind; /* pictures take longer than a display frame */
} GpuQueue;

/* Alarm for a display whose swaps can block while earlier frames queue. */
double gpu_pace_after_swap(const GpuPace *, const GpuScene *, const GpuHold *,
                           const GpuQueue *);

/* PICTURE was handed to the GPU. */
void gpu_queue_add(GpuQueue *, void *picture);
/* Call before choosing the next scene. Waits for the GPU only while it is behind,
 * so newer scenes replace the waiting one. */
void gpu_queue_wait(GpuQueue *, double interval);
void gpu_queue_clear(GpuQueue *);
#endif
