#include "gpu.h"
#include "../gpu/renderer.h"
#include "../../runtime/threading.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <pthread.h>
#include <stdlib.h>

int android_scene3d_gpu(void *, void *, unsigned, int, int) __attribute__((weak));
void android_scene3d_gpu_close(void) __attribute__((weak));

static struct {
  pthread_mutex_t life, lock;
  ZxExecutor *executor;
  GpuScene *pending, *current;
  int queued;
  ANativeWindow *window;
  EGLDisplay display;
  EGLConfig config;
  EGLContext context;
  EGLSurface idle, surface;
  GpuRenderer *renderer;
} gpu = {.life = PTHREAD_MUTEX_INITIALIZER, .lock = PTHREAD_MUTEX_INITIALIZER};

static _Noreturn void fail(const char *message) {
  __android_log_print(ANDROID_LOG_FATAL, "ZX GPU", "%s (EGL 0x%x)", message,
                      eglGetError());
  abort();
}

static void release_window(int lost) {
  if (gpu.surface != EGL_NO_SURFACE) {
    if (lost) {
      eglMakeCurrent(gpu.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    } else if (!eglMakeCurrent(gpu.display, gpu.idle, gpu.idle, gpu.context)) {
      fail("cannot detach the GLES3 window surface");
    }
    eglDestroySurface(gpu.display, gpu.surface);
    gpu.surface = EGL_NO_SURFACE;
  }
  if (gpu.window) {
    ANativeWindow_release(gpu.window);
    gpu.window = NULL;
  }
}

static void destroy_context(int lost) {
  if (gpu.context == EGL_NO_CONTEXT) {
    return;
  }
  release_window(lost);
  if (!lost && !eglMakeCurrent(gpu.display, gpu.idle, gpu.idle, gpu.context)) {
    fail("cannot bind the GLES3 context for teardown");
  }
  gpu_renderer_destroy(gpu.renderer);
  gpu.renderer = NULL;
  if (android_scene3d_gpu_close) {
    android_scene3d_gpu_close();
  }
  eglMakeCurrent(gpu.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(gpu.display, gpu.idle);
  eglDestroyContext(gpu.display, gpu.context);
  gpu.idle = EGL_NO_SURFACE;
  gpu.context = EGL_NO_CONTEXT;
}

static void create_context(void) {
  gpu.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (gpu.display == EGL_NO_DISPLAY || !eglInitialize(gpu.display, NULL, NULL) ||
      !eglBindAPI(EGL_OPENGL_ES_API)) {
    fail("cannot initialize EGL");
  }
  const EGLint attributes[] = {EGL_SURFACE_TYPE,
                               EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
                               EGL_RENDERABLE_TYPE,
                               EGL_OPENGL_ES3_BIT,
                               EGL_RED_SIZE,
                               8,
                               EGL_GREEN_SIZE,
                               8,
                               EGL_BLUE_SIZE,
                               8,
                               EGL_ALPHA_SIZE,
                               8,
                               EGL_STENCIL_SIZE,
                               8,
                               EGL_NONE};
  EGLint count = 0;
  if (!eglChooseConfig(gpu.display, attributes, &gpu.config, 1, &count) || count != 1) {
    fail("no GLES3 window configuration");
  }
  const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  const EGLint idle[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
  gpu.context = eglCreateContext(gpu.display, gpu.config, EGL_NO_CONTEXT, version);
  gpu.idle = eglCreatePbufferSurface(gpu.display, gpu.config, idle);
  if (gpu.context == EGL_NO_CONTEXT || gpu.idle == EGL_NO_SURFACE ||
      !eglMakeCurrent(gpu.display, gpu.idle, gpu.idle, gpu.context)) {
    fail("cannot create the GLES3 context");
  }
  char error[256];
  GpuRenderHost host = {.three = android_scene3d_gpu};
  gpu.renderer = gpu_renderer_create(&host, error, sizeof error);
  if (!gpu.renderer) {
    fail(error);
  }
}

static void bind_window(void) {
  EGLint format;
  if (!eglGetConfigAttrib(gpu.display, gpu.config, EGL_NATIVE_VISUAL_ID, &format) ||
      ANativeWindow_setBuffersGeometry(gpu.window, 0, 0, format)) {
    fail("cannot configure the window buffers");
  }
  gpu.surface = eglCreateWindowSurface(gpu.display, gpu.config, gpu.window, NULL);
  if (gpu.surface == EGL_NO_SURFACE ||
      !eglMakeCurrent(gpu.display, gpu.surface, gpu.surface, gpu.context)) {
    fail("cannot bind the GLES3 window surface");
  }
  if (!eglSwapInterval(gpu.display, 1)) {
    fail("cannot synchronize presentation with the display");
  }
}

static void present(void) {
  if (!gpu.renderer || !gpu.current || gpu.surface == EGL_NO_SURFACE) {
    return;
  }
  EGLint width = 0, height = 0;
  if (!eglQuerySurface(gpu.display, gpu.surface, EGL_WIDTH, &width) ||
      !eglQuerySurface(gpu.display, gpu.surface, EGL_HEIGHT, &height)) {
    fail("cannot query the window surface size");
  }
  gpu_renderer_viewport(gpu.renderer, width, height);
  int result = gpu_renderer_draw(gpu.renderer, gpu.current, 0, 1);
  if (result < 0) {
    fail(gpu_renderer_error(gpu.renderer));
  }
  if (result && !eglSwapBuffers(gpu.display, gpu.surface)) {
    if (eglGetError() != EGL_CONTEXT_LOST) {
      fail("cannot present the GLES3 surface");
    }
    ANativeWindow *window = gpu.window;
    gpu.window = NULL;
    destroy_context(1);
    create_context();
    gpu.window = window;
    bind_window();
    present();
  }
}

static void draw(void *unused) {
  (void)unused;
  pthread_mutex_lock(&gpu.lock);
  GpuScene *next = gpu.pending;
  gpu.pending = NULL;
  gpu.queued = 0;
  pthread_mutex_unlock(&gpu.lock);
  if (next) {
    if (gpu.renderer) {
      gpu_renderer_forget(gpu.renderer);
    }
    gpu_scene_destroy(gpu.current);
    gpu.current = next;
  }
  present();
}

static void open_window(void *window) {
  if (gpu.context == EGL_NO_CONTEXT) {
    create_context();
  }
  release_window(0);
  gpu.window = window;
  if (gpu.window) {
    bind_window();
    present();
  }
}

static void close_all(void *unused) {
  (void)unused;
  destroy_context(0);
  gpu_scene_destroy(gpu.current);
  gpu.current = NULL;
}

static ZxExecutor *executor(void) {
  if (!gpu.executor) {
    ZxExecutorConfig config = {.workers = 1, .capacity = 4, .name = "zx-gpu"};
    gpu.executor = zx_executor_create(&config);
    if (!gpu.executor) {
      fail("cannot start the render executor");
    }
  }
  return gpu.executor;
}

void android_gpu_surface(JNIEnv *env, jobject surface) {
  pthread_mutex_lock(&gpu.life);
  if (surface || gpu.executor) {
    ANativeWindow *window = surface ? ANativeWindow_fromSurface(env, surface) : NULL;
    if (surface && !window) {
      fail("cannot acquire the Android Surface");
    }
    if (zx_executor_call(executor(), open_window, window)) {
      fail("Surface handoff to the render executor failed");
    }
  }
  pthread_mutex_unlock(&gpu.life);
}

void android_gpu_submit(GpuScene *scene) {
  pthread_mutex_lock(&gpu.life);
  ZxExecutor *render = executor();
  pthread_mutex_lock(&gpu.lock);
  GpuScene *old = gpu.pending;
  gpu.pending = scene;
  int queued = gpu.queued;
  gpu.queued = 1;
  pthread_mutex_unlock(&gpu.lock);
  gpu_scene_destroy(old);
  if (!queued && zx_executor_submit(render, (ZxTask){.run = draw})) {
    fail("render executor rejected a frame");
  }
  pthread_mutex_unlock(&gpu.life);
}

void android_gpu_stop(void) {
  pthread_mutex_lock(&gpu.life);
  if (gpu.executor) {
    if (zx_executor_call(gpu.executor, close_all, NULL) ||
        zx_executor_destroy(gpu.executor)) {
      fail("cannot stop the render executor");
    }
    gpu.executor = NULL;
  }
  gpu_scene_destroy(gpu.pending);
  gpu.pending = NULL;
  gpu.queued = 0;
  pthread_mutex_unlock(&gpu.life);
}
