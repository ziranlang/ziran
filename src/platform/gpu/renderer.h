#ifndef ZIRAN_GPU_RENDERER_H
#define ZIRAN_GPU_RENDERER_H
#include "scene.h"
typedef struct GpuRenderer GpuRenderer;

typedef struct {
  void *user;
  int (*three)(void *, void *, unsigned framebuffer, int width, int height);
} GpuRenderHost;

GpuRenderer *gpu_renderer_create(const GpuRenderHost *, char *, size_t);
int gpu_renderer_draw(GpuRenderer *, const GpuScene *, unsigned target, int force);
void gpu_renderer_viewport(GpuRenderer *, int width, int height);
void gpu_renderer_forget(GpuRenderer *);
const char *gpu_renderer_error(const GpuRenderer *);
void gpu_renderer_destroy(GpuRenderer *);
#endif
