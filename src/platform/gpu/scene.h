#ifndef ZIRAN_GPU_SCENE_H
#define ZIRAN_GPU_SCENE_H
#include "../../app.h"
#include "../../ui/radial_gauge.h"
#include <stdint.h>
typedef struct GpuScene GpuScene;
typedef struct GpuBuilder GpuBuilder;
typedef struct GpuImage GpuImage;

typedef struct {
  const unsigned char *pixels;
  int width, height;
  size_t stride;
  int mask;
} GpuPixels;

typedef struct {
  void *user;
  int (*text)(void *, GpuBuilder *, const AppText *);
  int (*image)(void *, GpuBuilder *, const AppImage *);
  int (*box)(void *, GpuBuilder *, const AppRect *);
  int (*button)(void *, GpuBuilder *, const AppButton *);
  int (*editor)(void *, GpuBuilder *, const AppEditor *);
  void *(*retain_three)(void *, const AppImage *);
  void (*release_three)(void *, void *);
  float scale;
} GpuCapture;

GpuScene *gpu_scene_capture(const App *, const GpuCapture *, char *, size_t);
void gpu_scene_destroy(GpuScene *);
int gpu_scene_width(const GpuScene *);
int gpu_scene_height(const GpuScene *);
size_t gpu_scene_vertex_count(const GpuScene *);
size_t gpu_scene_batch_count(const GpuScene *);
/* A single-colour rounded box whose smoothed edge is drawn in full. */
int gpu_builder_round_fill(GpuBuilder *, float, float, float, float, float,
                           unsigned long);
/* The gauge's circle, ring and marks as shapes; its counter is text. */
int gpu_builder_gauge(GpuBuilder *, const RadialGauge *, float, float, float, float);
int gpu_builder_rect(GpuBuilder *, float, float, float, float, float, float,
                     unsigned long, unsigned long);
int gpu_builder_texture(GpuBuilder *, const GpuPixels *, float, float, float, float,
                        float, uint32_t);
int gpu_builder_texture_uv(GpuBuilder *, const GpuPixels *, float, float, float, float,
                           float, uint32_t, float, float, float, float);
int gpu_builder_glyph(GpuBuilder *, const GpuPixels *, float, float, unsigned long);
int gpu_builder_push(GpuBuilder *, const float *transform, const AppClip *clip);
void gpu_builder_pop(GpuBuilder *);
GpuImage *gpu_image_create(const GpuPixels *);
void gpu_image_retain(GpuImage *);
void gpu_image_release(GpuImage *);
int gpu_image_width(const GpuImage *);
int gpu_image_height(const GpuImage *);
int gpu_builder_image(GpuBuilder *, GpuImage *, float x, float y, float w, float h,
                      float radius, uint32_t tint, float u0, float v0, float u1,
                      float v1);
int gpu_builder_glyph_image(GpuBuilder *, GpuImage *mask, float x, float y, float w,
                            float h, unsigned long color, float u0, float v0, float u1,
                            float v1);
#endif
