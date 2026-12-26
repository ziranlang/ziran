#ifndef ZIRAN_GPU_RENDERER_H
#define ZIRAN_GPU_RENDERER_H
#include "scene.h"
typedef struct GpuRenderer GpuRenderer;

enum { GPU_REPAIR_LIMIT = 3 };

typedef struct {
  void *user;
  int (*three)(void *, void *, unsigned framebuffer, int width, int height);
  int (*buffer_age)(void *);
  /* One declaration before drawing, including all disjoint back-buffer repairs. */
  void (*damage_region)(void *, const int bounds[4], const int *rects, int count);
  /* Draw the text kinds, which blend red, green and blue separately. This needs
   * GL_EXT_blend_func_extended; without it the renderer is not created. */
  int text_kinds;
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
 * tiles can serve pending uploads. Needs the context. */
void gpu_renderer_sweep(GpuRenderer *);
const char *gpu_renderer_error(const GpuRenderer *);
int gpu_renderer_damage(const GpuRenderer *, int rect[4]);
#if ZIRAN_ANDROID_FRAME_TIMING
/* Monotonic nanoseconds at upload start, after textures and after vertices. */
const uint64_t *gpu_renderer_upload_times(const GpuRenderer *);
#endif
void gpu_renderer_destroy(GpuRenderer *);
#endif
