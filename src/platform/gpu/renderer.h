#ifndef ZIRAN_GPU_RENDERER_H
#define ZIRAN_GPU_RENDERER_H
#include "scene.h"
typedef struct GpuRenderer GpuRenderer;

enum { GPU_REPAIR_LIMIT = 3 };

enum { GPU_THREE_COMPLETE = 2 };

typedef struct {
  void *user;
  int (*three)(void *, void *, unsigned framebuffer, int width, int height);
  int (*buffer_age)(void *);
  /* One declaration before drawing, including all disjoint back-buffer repairs. */
  void (*damage_region)(void *, const int bounds[4], const int *rects, int count);
  /* Draw the text kinds, which blend red, green and blue separately. This needs
   * GL_EXT_blend_func_extended; without it the renderer is not created. */
  int text_kinds;
  /* Optional immutable frame identity. A nonzero serial permits reusing a
   * completed color target until trim. Pending draws must not return
   * GPU_THREE_COMPLETE. This provider resolves its own depth offscreen. */
  uint64_t (*three_serial)(void *frame);
  /* Draw the original sample grid into a depth-backed texture. The compositor
   * resolves it with one linear lookup per aligned output pixel. */
  int (*three_samples)(void *, void *, unsigned framebuffer, int width, int height);
} GpuRenderHost;

GpuRenderer *gpu_renderer_create(const GpuRenderHost *, char *, size_t);
int gpu_renderer_draw(GpuRenderer *, const GpuScene *, unsigned target, int force);
/* Draws a prepared page offscreen, so its shaders and uploads exist before the
 * app first shows it. */
int gpu_renderer_warm(GpuRenderer *, const GpuScene *);
void gpu_renderer_viewport(GpuRenderer *, int width, int height);
void gpu_renderer_forget(GpuRenderer *);
/* Releases unused images and spare texture storage. Needs the context. */
void gpu_renderer_trim(GpuRenderer *);
/* After destroying a scene, release unreferenced pictures. A bounded set of small
 * tiles can serve pending uploads and the next scrolling row. Needs the context. */
void gpu_renderer_sweep(GpuRenderer *);
/* Stage a fresh decode before its first capture. Failure keeps CPU pixels. */
int gpu_renderer_prepare_tile(GpuRenderer *, GpuImage *);
/* Stage one captured thumbnail approaching the scroll port at TIME. */
int gpu_renderer_prepare_reveal(GpuRenderer *, const GpuScene *, double time);
const char *gpu_renderer_error(const GpuRenderer *);
int gpu_renderer_damage(const GpuRenderer *, int rect[4]);
#if ZIRAN_ANDROID_FRAME_TIMING
/* Monotonic nanoseconds. The first three marks enclose the texture and
 * vertex phases. The create/refill pairs mark the slowest individual transfer of
 * each kind, or zero when no texture was created or refilled. */
enum {
  GPU_UPLOAD_START,
  GPU_TEXTURES_READY,
  GPU_VERTICES_READY,
  GPU_TABLE_MATCHED,
  GPU_OLD_RETIRED,
  GPU_IMMEDIATE_READY,
  GPU_TRANSFERS_DONE,
  GPU_CREATE_START,
  GPU_CREATE_END,
  GPU_REFILL_START,
  GPU_REFILL_END,
  GPU_REGIONS_DRAWN,
  GPU_UPLOAD_MARKS
};

const uint64_t *gpu_renderer_upload_times(const GpuRenderer *);
#endif
void gpu_renderer_destroy(GpuRenderer *);
#endif
