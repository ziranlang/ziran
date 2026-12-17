#include "gpu.h"
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>

struct X11Gpu {
  Display *connection;
  EGLDisplay display;
  EGLContext context;
  EGLSurface surface;
};

static int failed(char *error, unsigned size, const char *operation) {
  EGLint code = eglGetError();
  if (error && size) {
    snprintf(error, size, "%s (EGL 0x%04x)", operation, code);
  }
  return 0;
}

X11Gpu *x11_gpu_open(const char *name, Window window, char *error, unsigned size) {
  X11Gpu *gpu = calloc(1, sizeof *gpu);
  if (!gpu) {
    failed(error, size, "cannot allocate X11 GPU provider");
    return NULL;
  }
  gpu->display = EGL_NO_DISPLAY;
  gpu->context = EGL_NO_CONTEXT;
  gpu->surface = EGL_NO_SURFACE;
  gpu->connection = XOpenDisplay(name);
  if (!gpu->connection) {
    failed(error, size, "cannot open render thread X11 connection");
    goto fail;
  }
  XWindowAttributes window_attributes;
  if (!XGetWindowAttributes(gpu->connection, window, &window_attributes)) {
    failed(error, size, "cannot query render window");
    goto fail;
  }
  gpu->display = eglGetDisplay((EGLNativeDisplayType)gpu->connection);
  if (gpu->display == EGL_NO_DISPLAY || !eglInitialize(gpu->display, NULL, NULL) ||
      !eglBindAPI(EGL_OPENGL_ES_API)) {
    failed(error, size, "cannot initialize EGL OpenGL ES display");
    goto fail;
  }
  const EGLint attributes[] = {EGL_SURFACE_TYPE,
                               EGL_WINDOW_BIT,
                               EGL_RENDERABLE_TYPE,
                               EGL_OPENGL_ES3_BIT,
                               EGL_RED_SIZE,
                               8,
                               EGL_GREEN_SIZE,
                               8,
                               EGL_BLUE_SIZE,
                               8,
                               EGL_STENCIL_SIZE,
                               8,
                               EGL_NONE};
  EGLint count = 0;
  if (!eglChooseConfig(gpu->display, attributes, NULL, 0, &count) || count < 1) {
    failed(error, size, "no GLES3 window configuration");
    goto fail;
  }
  EGLConfig *configs = calloc((size_t)count, sizeof *configs);
  if (!configs) {
    failed(error, size, "cannot allocate EGL configurations");
    goto fail;
  }
  EGLConfig selected = NULL;
  EGLint actual = 0;
  if (eglChooseConfig(gpu->display, attributes, configs, count, &actual)) {
    VisualID visual = XVisualIDFromVisual(window_attributes.visual);
    for (EGLint i = 0; i < actual; ++i) {
      EGLint id = 0;
      if (eglGetConfigAttrib(gpu->display, configs[i], EGL_NATIVE_VISUAL_ID, &id) &&
          (VisualID)id == visual) {
        selected = configs[i];
        break;
      }
    }
  }
  free(configs);
  if (!selected) {
    failed(error, size, "no GLES3 configuration matches window visual");
    goto fail;
  }
  const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  gpu->context =
      eglCreateContext(gpu->display, selected, EGL_NO_CONTEXT, context_attributes);
  if (gpu->context == EGL_NO_CONTEXT) {
    failed(error, size, "cannot create GLES3 context");
    goto fail;
  }
  gpu->surface =
      eglCreateWindowSurface(gpu->display, selected, (EGLNativeWindowType)window, NULL);
  if (gpu->surface == EGL_NO_SURFACE ||
      !eglMakeCurrent(gpu->display, gpu->surface, gpu->surface, gpu->context)) {
    failed(error, size, "cannot bind GLES3 window surface");
    goto fail;
  }
  GLint major = 0;
  glGetIntegerv(GL_MAJOR_VERSION, &major);
  if (major < 3 || !eglSwapInterval(gpu->display, 1)) {
    failed(error, size, "GLES3 or synchronized presentation unavailable");
    goto fail;
  }
  if (error && size) {
    error[0] = 0;
  }
  return gpu;
fail:
  x11_gpu_close(gpu);
  return NULL;
}

int x11_gpu_present(X11Gpu *gpu, char *error, unsigned size) {
  if (!gpu || !eglSwapBuffers(gpu->display, gpu->surface)) {
    return failed(error, size, "cannot present GLES3 window");
  }
  return 1;
}

void x11_gpu_close(X11Gpu *gpu) {
  if (!gpu) {
    return;
  }
  if (gpu->display != EGL_NO_DISPLAY) {
    if (eglGetCurrentContext() == gpu->context) {
      eglMakeCurrent(gpu->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    if (gpu->surface != EGL_NO_SURFACE) {
      eglDestroySurface(gpu->display, gpu->surface);
    }
    if (gpu->context != EGL_NO_CONTEXT) {
      eglDestroyContext(gpu->display, gpu->context);
    }
    eglTerminate(gpu->display);
  }
  if (gpu->connection) {
    XCloseDisplay(gpu->connection);
  }
  free(gpu);
}

EGLContext x11_gpu_context(const X11Gpu *gpu) {
  return gpu ? gpu->context : EGL_NO_CONTEXT;
}

EGLDisplay x11_gpu_display(const X11Gpu *gpu) {
  return gpu ? gpu->display : EGL_NO_DISPLAY;
}
