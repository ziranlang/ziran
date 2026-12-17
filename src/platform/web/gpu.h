#ifndef ZIRAN_WEB_GPU_H
#define ZIRAN_WEB_GPU_H
#include "../gpu/renderer.h"
typedef struct WebGpu WebGpu;
WebGpu *web_gpu_open(const char *selector, const GpuRenderHost *, char *, size_t);
int web_gpu_present(WebGpu *, GpuScene *next, int width, int height, int force, char *,
                    size_t);
int web_gpu_current(WebGpu *);
void web_gpu_close(WebGpu *);
#endif
