#ifndef ZIRAN_X11_GPU_H
#define ZIRAN_X11_GPU_H

#include <EGL/egl.h>
#include <X11/Xlib.h>

/* Create, use and destroy on the render thread. The UI thread keeps the
 * window alive until close returns. A separate X connection avoids sharing
 * Xlib state with input dispatch. No alternate renderer on failure. */
typedef struct X11Gpu X11Gpu;
X11Gpu *x11_gpu_open(const char *display_name, Window window, char *error,
                     unsigned error_size);
int x11_gpu_present(X11Gpu *, char *error, unsigned error_size);
void x11_gpu_close(X11Gpu *);
/* Borrowed handles; render thread only, valid until close. */
EGLContext x11_gpu_context(const X11Gpu *);
EGLDisplay x11_gpu_display(const X11Gpu *);

#endif
