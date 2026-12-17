#ifndef ZIRAN_GPU_THREE_SNAPSHOT_H
#define ZIRAN_GPU_THREE_SNAPSHOT_H
#include "../../ui/scene3d.h"
typedef unsigned char *(*GpuThreeDecoder)(const AppImage *, int *, int *);
Scene3d *gpu_three_snapshot(const Scene3d *, GpuThreeDecoder);
void gpu_three_snapshot_destroy(Scene3d *);
unsigned char *gpu_three_snapshot_decode(const AppImage *, int *, int *);
#endif
