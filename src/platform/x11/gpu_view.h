#ifndef ZIRAN_X11_GPU_VIEW_H
#define ZIRAN_X11_GPU_VIEW_H
#include "gpu.h"
#include "../gpu/renderer.h"

typedef struct X11GpuView X11GpuView;
X11GpuView *x11_gpu_view_open(const char *, Window, const GpuCapture *,
                              const GpuRenderHost *, void (*render_close)(void), char *,
                              size_t);
int x11_gpu_view_draw(X11GpuView *, const App *, int exposed, char *, size_t);
/* Rasters a page an app prepared while nobody sees it: builds its shaders and
 * uploads offscreen. Never fails the view. */
int x11_gpu_view_warm(X11GpuView *, const App *, char *, size_t);
/* Views that OWNER drives stop until the next scene. Returns the moment they show. */
double x11_gpu_view_hold(X11GpuView *, int owner);
void x11_gpu_view_present(X11GpuView *);
void x11_gpu_view_invalidate(X11GpuView *);
void x11_gpu_view_close(X11GpuView *);
/* End the process after an X11 error, on any thread and with the view open. */
_Noreturn void x11_gpu_exit(void);
/* Device pixels per layout unit, for whoever prepares pictures. */
float x11_gpu_scale(void);
#endif
