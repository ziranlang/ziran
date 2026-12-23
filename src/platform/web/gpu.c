#include "gpu.h"
#include <emscripten/html5.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct WebGpu {
  EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context;
  GpuRenderer *renderer;
  GpuScene *scene;
  char *selector;
  int width, height;
  int lost;
  GpuRenderHost host;
  void (*changed)(int);
};

static int preserved(void *user) {
  (void)user;
  return 1;
}

static void report(char *error, size_t capacity, const char *message) {
  if (error && capacity) {
    snprintf(error, capacity, "%s", message);
  }
}

static int current(WebGpu *gpu, char *error, size_t capacity) {
  if (emscripten_webgl_make_context_current(gpu->context) !=
      EMSCRIPTEN_RESULT_SUCCESS) {
    report(error, capacity, "cannot make the WebGL 2 context current");
    return 0;
  }
  return 1;
}

/* A page that handles this event gets a new context later. */
static EM_BOOL context_lost(int type, const void *event, void *user) {
  (void)type;
  (void)event;
  WebGpu *gpu = user;
  gpu->lost = 1;
  if (current(gpu, NULL, 0)) {
    gpu_renderer_destroy(gpu->renderer);
    gpu->renderer = NULL;
    if (gpu->changed) {
      gpu->changed(0);
    }
  }
  return EM_TRUE;
}

static EM_BOOL context_restored(int type, const void *event, void *user) {
  (void)type;
  (void)event;
  WebGpu *gpu = user;
  gpu->lost = 0;
  if (gpu->changed) {
    gpu->changed(1);
  }
  return EM_TRUE;
}

static void watch(WebGpu *gpu, em_webgl_context_callback lost,
                  em_webgl_context_callback restored) {
  emscripten_set_webglcontextlost_callback(gpu->selector, gpu, EM_FALSE, lost);
  emscripten_set_webglcontextrestored_callback(gpu->selector, gpu, EM_FALSE, restored);
}

static int renderer(WebGpu *gpu, char *error, size_t capacity) {
  if (!gpu->renderer) {
    gpu->renderer = gpu_renderer_create(&gpu->host, error, capacity);
    gpu_renderer_viewport(gpu->renderer, gpu->width, gpu->height);
  }
  return gpu->renderer != NULL;
}

int web_gpu_current(WebGpu *gpu) {
  return gpu && current(gpu, NULL, 0);
}

void web_gpu_sweep(WebGpu *gpu) {
  if (gpu && !gpu->lost && web_gpu_current(gpu)) {
    gpu_renderer_sweep(gpu->renderer);
  }
}

void web_gpu_close(WebGpu *gpu) {
  if (!gpu) {
    return;
  }
  if (gpu->context > 0 && emscripten_webgl_make_context_current(gpu->context) ==
                              EMSCRIPTEN_RESULT_SUCCESS) {
    gpu_renderer_destroy(gpu->renderer);
  }
  gpu_scene_destroy(gpu->scene);
  if (gpu->context > 0) {
    watch(gpu, NULL, NULL);
    emscripten_webgl_destroy_context(gpu->context);
  }
  free(gpu->selector);
  free(gpu);
}

WebGpu *web_gpu_open(const char *selector, const GpuRenderHost *host,
                     void (*context)(int), char *error, size_t capacity) {
  WebGpu *gpu = selector ? calloc(1, sizeof *gpu) : NULL;
  char *copy = gpu ? malloc(strlen(selector) + 1) : NULL;
  if (!copy) {
    free(gpu);
    report(error, capacity, "cannot allocate the WebGL 2 presenter");
    return NULL;
  }
  gpu->selector = strcpy(copy, selector);
  EmscriptenWebGLContextAttributes attributes;
  emscripten_webgl_init_context_attributes(&attributes);
  attributes.majorVersion = 2;
  attributes.minorVersion = 0;
  attributes.alpha = EM_TRUE;
  attributes.depth = EM_FALSE;
  attributes.stencil = EM_FALSE;
  attributes.antialias = EM_FALSE;
  attributes.premultipliedAlpha = EM_TRUE;
  attributes.preserveDrawingBuffer = EM_TRUE;
  gpu->context = emscripten_webgl_create_context(gpu->selector, &attributes);
  if (gpu->context <= 0) {
    gpu->context = 0;
    web_gpu_close(gpu);
    report(error, capacity, "WebGL 2 is unavailable");
    return NULL;
  }
  if (!current(gpu, error, capacity)) {
    web_gpu_close(gpu);
    return NULL;
  }
  gpu->host = host ? *host : (GpuRenderHost){0};
  gpu->host.buffer_age = preserved;
  if (!renderer(gpu, error, capacity)) {
    web_gpu_close(gpu);
    return NULL;
  }
  gpu->changed = context;
  watch(gpu, context_lost, context_restored);
  return gpu;
}

int web_gpu_present(WebGpu *gpu, GpuScene *next, int width, int height, int force,
                    char *error, size_t capacity) {
  if (!gpu || width <= 0 || height <= 0) {
    gpu_scene_destroy(next);
    report(error, capacity, "invalid WebGL 2 presentation");
    return -1;
  }
  if (gpu->lost) {
    gpu_scene_destroy(next);
    return 0;
  }
  if (width != gpu->width || height != gpu->height) {
    if (emscripten_set_canvas_element_size(gpu->selector, width, height) !=
        EMSCRIPTEN_RESULT_SUCCESS) {
      gpu_scene_destroy(next);
      report(error, capacity, "cannot size the WebGL 2 canvas");
      return -1;
    }
    gpu->width = width;
    gpu->height = height;
    gpu_renderer_viewport(gpu->renderer, width, height);
    force = 1;
  }
  GpuScene *scene = next ? next : gpu->scene;
  if (!scene || (!next && !force)) {
    return 0;
  }
  if (!current(gpu, error, capacity) || !renderer(gpu, error, capacity)) {
    gpu_scene_destroy(next);
    return -1;
  }
  int result = gpu_renderer_draw(gpu->renderer, scene, 0, force);
  if (result && emscripten_is_webgl_context_lost(gpu->context)) {
    gpu->lost = 1; /* its event is on the way */
    result = 0;
  }
  if (result < 0) {
    report(error, capacity, gpu_renderer_error(gpu->renderer));
    gpu_renderer_forget(gpu->renderer);
  }
  if (next) {
    gpu_scene_destroy(gpu->scene);
    gpu->scene = next;
    gpu_renderer_sweep(gpu->renderer);
  }
  return result;
}
