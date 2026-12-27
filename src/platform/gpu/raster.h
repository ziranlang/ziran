#ifndef ZIRAN_GPU_RASTER_H
#define ZIRAN_GPU_RASTER_H
#include "scene.h"
#include <stddef.h>
#include <stdint.h>

/* Draws a GpuScene on the CPU, pixel for pixel as renderer.c's shaders draw it, into
 * a frame of premultiplied BGRA words (0xAARRGGBB), top row first. It needs no GPU
 * and no graphics library: a window shows the frame with the platform's own
 * blitter. Three views are not drawn; a scene with one fails. */
typedef struct GpuRaster GpuRaster;

GpuRaster *gpu_raster_create(char *error, size_t capacity);
/* Same results as gpu_renderer_draw: 1 drew, 0 nothing changed, -1 failed. Only
 * what changed since the last scene is drawn again unless FORCE is set. */
int gpu_raster_draw(GpuRaster *, const GpuScene *, int force);
void gpu_raster_viewport(GpuRaster *, int width, int height);
void gpu_raster_forget(GpuRaster *);
/* The last frame, or NULL before the first. */
const uint32_t *gpu_raster_pixels(const GpuRaster *, int *width, int *height);
/* The pixels the last draw changed, as left, top, width and height; 0 when it drew
 * the whole frame. */
int gpu_raster_damage(const GpuRaster *, int rect[4]);
/* Frees the layers of opacity groups until a scene needs them again. */
void gpu_raster_trim(GpuRaster *);
const char *gpu_raster_error(const GpuRaster *);
void gpu_raster_destroy(GpuRaster *);
#endif
