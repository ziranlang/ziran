#ifndef ZIRAN_GPU_THREE_SNAPSHOT_H
#define ZIRAN_GPU_THREE_SNAPSHOT_H
#include "../../ui/scene3d.h"
/* Returns no pixels and a width of -1 while the picture is still being decoded. */
typedef unsigned char *(*GpuThreeDecoder)(const AppImage *, int *, int *);
typedef struct GpuThreeCache GpuThreeCache;
typedef struct GpuThreeFrame GpuThreeFrame;
GpuThreeCache *gpu_three_cache_create(GpuThreeDecoder);
void gpu_three_cache_destroy(GpuThreeCache *);
/* Lets go of what the KEPT frames don't show, the oldest first, until at most BUDGET
 * bytes of textures are left of it. */
void gpu_three_cache_trim(GpuThreeCache *, size_t budget, GpuThreeFrame *const *kept,
                          size_t count);
Scene3d *gpu_three_snapshot(GpuThreeCache *, const Scene3d *);
void gpu_three_snapshot_destroy(Scene3d *);
/* A copy of a snapshot's pixels, or NULL once a texture took them. */
unsigned char *gpu_three_snapshot_decode(const AppImage *, int *, int *);
/* For a renderer that keeps a texture for each picture: the pixels move to it, so they
 * don't stay in main memory. The texture then holds PICTURE, which is the image's
 * bytes, for as long as it is wanted. A picture whose texture went first, as with a
 * lost context, is decoded again by the next snapshot. */
unsigned char *gpu_three_picture_take(const AppImage *, int *, int *);
int gpu_three_picture_wanted(const void *picture);
void gpu_three_picture_gone(const void *picture);
GpuThreeFrame *gpu_three_frame(GpuThreeCache *, const Scene3d *);
const Scene3d *gpu_three_frame_scene(const GpuThreeFrame *);
/* A number of its own for every frame of this program, also after the frame is freed.
 */
uint64_t gpu_three_frame_serial(const GpuThreeFrame *);
/* No when a texture of the frame went; it has to be captured again. */
int gpu_three_frame_usable(const GpuThreeFrame *);
GpuThreeFrame *gpu_three_frame_retain(GpuThreeFrame *);
void gpu_three_frame_release(GpuThreeFrame *);

/* The frame that each canvas of a window shows. A canvas keeps its frame when the
 * others around it come and go, as in a carousel. Canvases without an id go by
 * their order. */
typedef struct {
  GpuThreeFrame **frames;
  uint64_t *ids;
  size_t count, next;
} GpuThreeShown;

/* The place for the next canvas in paint order, or NULL without memory. */
GpuThreeFrame **gpu_three_shown_next(GpuThreeShown *, uint64_t canvas);
/* After the last canvas: lets go of those that were not there. */
void gpu_three_shown_end(GpuThreeShown *);
#endif
