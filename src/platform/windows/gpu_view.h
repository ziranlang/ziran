#ifndef ZIRAN_WINDOWS_GPU_VIEW_H
#define ZIRAN_WINDOWS_GPU_VIEW_H
#include "gpu.h"
#include "../gpu/renderer.h"

typedef struct WindowsGpuView WindowsGpuView;
WindowsGpuView *windows_gpu_view_open(HWND window, const GpuCapture *,
                                      const GpuRenderHost *, void (*render_close)(void),
                                      char *, size_t);
int windows_gpu_view_draw(WindowsGpuView *, const App *, int exposed, char *, size_t);
/* Views that OWNER drives stop until the next scene. Returns the moment they show. */
double windows_gpu_view_hold(WindowsGpuView *, int owner);
void windows_gpu_view_present(WindowsGpuView *);
void windows_gpu_view_invalidate(WindowsGpuView *);
void windows_gpu_view_close(WindowsGpuView *);
#endif
