#ifndef ZIRAN_X11_GPU_CAPTURE_H
#define ZIRAN_X11_GPU_CAPTURE_H
#include "../gpu/renderer.h"
#include "text.h"

const GpuCapture *x11_gpu_capture(X11TextFont *(*font)(int, float, int, int));
/* The window's pixels per layout unit and its size in them. Returns whether that is
 * new, so that the same scene has to be drawn again. */
int x11_gpu_capture_window(float scale, int width, int height);
const GpuRenderHost *x11_gpu_render_host(void);
void x11_gpu_render_close(void);
GpuScene *x11_gpu_capture_scene(const App *, const GpuCapture *, char *error,
                                size_t capacity);
int x11_gpu_images_descriptor(void);
int x11_gpu_images_collect(void);
void x11_gpu_capture_close(void);

/* Desktop controls are painted again after their theme changed. */
void x11_gpu_controls_forget(void);
unsigned long x11_gpu_control_text(AppAppearance, unsigned long color);
int x11_gpu_capture_text(void *, GpuBuilder *, const AppText *);
#endif
