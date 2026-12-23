#ifndef ZIRAN_WEB_GPU_H
#define ZIRAN_WEB_GPU_H
#include "../gpu/renderer.h"
typedef struct WebGpu WebGpu;
/* The browser can take the graphics context away, for example from a page in the
 * background, and give a new one later. CONTEXT is called with 0 when it is gone, to
 * free what lies there, and with 1 when all has to be drawn anew. In between nothing
 * is. */
WebGpu *web_gpu_open(const char *selector, const GpuRenderHost *, void (*context)(int),
                     char *, size_t);
int web_gpu_present(WebGpu *, GpuScene *next, int width, int height, int force, char *,
                    size_t);
int web_gpu_current(WebGpu *);
/* Frees the textures of pictures that nobody holds any more. */
void web_gpu_sweep(WebGpu *);
void web_gpu_close(WebGpu *);
#endif
