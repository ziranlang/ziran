#ifndef ZIRAN_X11_GPU_H
#define ZIRAN_X11_GPU_H

#include <EGL/egl.h>
#include <X11/Xlib.h>

typedef struct X11Gpu X11Gpu;
X11Gpu *x11_gpu_open(const char *display_name, Window window, char *error,
                     unsigned error_size);
/* The size of the next picture. Call it before drawing. */
int x11_gpu_size(X11Gpu *, int width, int height, char *error, unsigned error_size);
int x11_gpu_present(X11Gpu *, char *error, unsigned error_size);
int x11_gpu_present_region(X11Gpu *, const int *rect, char *error, unsigned error_size);
int x11_gpu_buffer_age(X11Gpu *);
void x11_gpu_close(X11Gpu *);
EGLContext x11_gpu_context(const X11Gpu *);
EGLDisplay x11_gpu_display(const X11Gpu *);

#endif
