#ifndef ZIRAN_GPU_THREE_SNAPSHOT_H
#define ZIRAN_GPU_THREE_SNAPSHOT_H
#include "../../ui/scene3d.h"
/* Returns no pixels and a width of -1 while the picture is still being decoded. */
typedef unsigned char *(*GpuThreeDecoder)(const AppImage *, int *, int *);
typedef struct GpuThreeCache GpuThreeCache;
typedef struct GpuThreeFrame GpuThreeFrame;
GpuThreeCache *gpu_three_cache_create(GpuThreeDecoder);
void gpu_three_cache_destroy(GpuThreeCache *);
Scene3d *gpu_three_snapshot(GpuThreeCache *, const Scene3d *);
void gpu_three_snapshot_destroy(Scene3d *);
unsigned char *gpu_three_snapshot_decode(const AppImage *, int *, int *);
GpuThreeFrame *gpu_three_frame(GpuThreeCache *, const Scene3d *);
const Scene3d *gpu_three_frame_scene(const GpuThreeFrame *);
/* A number of its own for every frame of this program, also after the frame is freed.
 */
uint64_t gpu_three_frame_serial(const GpuThreeFrame *);
GpuThreeFrame *gpu_three_frame_retain(GpuThreeFrame *);
void gpu_three_frame_release(GpuThreeFrame *);
#endif
