#include "gpu.h"
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* EGL glue for the shared GLES3 renderer, mirroring the X11 provider on an
 * ANGLE display: the window is an HWND, the display the system default, and
 * configuration matching drops the X11 visual dance because ANGLE exposes
 * one pixel format per window bit depth. */

struct WindowsGpu {
  EGLDisplay display;
  EGLContext context;
  EGLSurface surface;
  int age;
  PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC damage;
};

static int extension(const char *list, const char *name) {
  size_t length = strlen(name);
  for (const char *at = list; at && (at = strstr(at, name)); at += length) {
    if ((at == list || at[-1] == ' ') && (at[length] == ' ' || at[length] == 0)) {
      return 1;
    }
  }
  return 0;
}

static int failed(char *error, unsigned size, const char *operation) {
  EGLint code = eglGetError();
  if (error && size) {
    snprintf(error, size, "%s (EGL 0x%04x)", operation, code);
  }
  return 0;
}

int windows_gpu_library(void) {
  return GetModuleHandleW(L"av_libglesv2.dll") || LoadLibraryW(L"av_libglesv2.dll");
}

WindowsGpu *windows_gpu_open(HWND window, char *error, unsigned size) {
  WindowsGpu *gpu = calloc(1, sizeof *gpu);
  if (!gpu) {
    failed(error, size, "cannot allocate Windows GPU provider");
    return NULL;
  }
  gpu->display = EGL_NO_DISPLAY;
  gpu->context = EGL_NO_CONTEXT;
  gpu->surface = EGL_NO_SURFACE;
  gpu->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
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
  if (eglChooseConfig(gpu->display, attributes, configs, count, &actual) &&
      actual > 0) {
    selected = configs[0];
  }
  free(configs);
  if (!selected) {
    failed(error, size, "no GLES3 configuration for the window");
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
  const char *extensions = eglQueryString(gpu->display, EGL_EXTENSIONS);
  gpu->age = extension(extensions, "EGL_EXT_buffer_age");
  if (extension(extensions, "EGL_KHR_swap_buffers_with_damage")) {
    gpu->damage = (PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC)eglGetProcAddress(
        "eglSwapBuffersWithDamageKHR");
  } else if (extension(extensions, "EGL_EXT_swap_buffers_with_damage")) {
    gpu->damage = (PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC)eglGetProcAddress(
        "eglSwapBuffersWithDamageEXT");
  }
  if (error && size) {
    error[0] = 0;
  }
  return gpu;
fail:
  windows_gpu_close(gpu);
  return NULL;
}

int windows_gpu_buffer_age(WindowsGpu *gpu) {
  EGLint age = 0;
  if (!gpu || !gpu->age ||
      !eglQuerySurface(gpu->display, gpu->surface, EGL_BUFFER_AGE_EXT, &age)) {
    return 0;
  }
  return age;
}

int windows_gpu_present_region(WindowsGpu *gpu, const int *rect, char *error,
                               unsigned size) {
  int presented;
  if (gpu && rect && gpu->damage) {
    EGLint region[4] = {rect[0], rect[1], rect[2], rect[3]};
    presented = gpu->damage(gpu->display, gpu->surface, region, 1);
  } else {
    presented = gpu && eglSwapBuffers(gpu->display, gpu->surface);
  }
  return presented ? 1 : failed(error, size, "cannot present GLES3 window");
}

int windows_gpu_present(WindowsGpu *gpu, char *error, unsigned size) {
  return windows_gpu_present_region(gpu, NULL, error, size);
}

void windows_gpu_close(WindowsGpu *gpu) {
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
  free(gpu);
}

EGLContext windows_gpu_context(const WindowsGpu *gpu) {
  return gpu ? gpu->context : EGL_NO_CONTEXT;
}

EGLDisplay windows_gpu_display(const WindowsGpu *gpu) {
  return gpu ? gpu->display : EGL_NO_DISPLAY;
}
