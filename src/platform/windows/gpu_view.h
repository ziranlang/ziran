#ifndef ZIRAN_WINDOWS_GPU_VIEW_H
#define ZIRAN_WINDOWS_GPU_VIEW_H
#include "gpu.h"
#include "../gpu/renderer.h"

typedef struct WindowsGpuView WindowsGpuView;
/* Whether windows draw on the CPU unless ZIRAN_RENDERER or the image says otherwise:
 * ziran.toml's [app] renderer picks renderer_cpu.c or renderer_gpu.c, which set it. */
extern const int windows_renderer_cpu;
/* RENDERER is the image's PlatformRendererGpu, PlatformRendererCpu or 0. */
WindowsGpuView *windows_gpu_view_open(HWND window, const GpuCapture *,
                                      const GpuRenderHost *, void (*render_close)(void),
                                      int renderer, char *, size_t);
int windows_gpu_view_draw(WindowsGpuView *, const App *, int exposed, char *, size_t);
/* Views that OWNER drives stop until the next scene. Returns the moment they show. */
double windows_gpu_view_hold(WindowsGpuView *, int owner);
void windows_gpu_view_present(WindowsGpuView *);
void windows_gpu_view_invalidate(WindowsGpuView *);
void windows_gpu_view_close(WindowsGpuView *);
#endif
