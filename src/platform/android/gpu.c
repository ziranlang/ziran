#include "gpu.h"
#include "../gpu/pace.h"
#include "../gpu/pictures.h"
#include "../gpu/renderer.h"
#include "../../runtime/threading.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <malloc.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#ifndef ZIRAN_ANDROID_FRAME_TIMING
#define ZIRAN_ANDROID_FRAME_TIMING 0
#endif
#if ZIRAN_ANDROID_FRAME_TIMING
#include "../gpu/internal.h"
#include <inttypes.h>
#include <math.h>
#include <time.h>

static uint64_t frame_now(void) {
  struct timespec time;
  if (clock_gettime(CLOCK_MONOTONIC, &time)) {
    return 0;
  }
  return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

static void frame_phase(int phase, uint64_t start, uint64_t end) {
  if (start && end >= start + UINT64_C(1000000)) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_PHASE",
                        "ZX_PHASE\t%d\t%" PRIu64 "\t%" PRIu64, phase, start, end);
  }
}

/* Phases 5–8 divide the texture interval (3). Keep the aggregate for
 * comparisons with earlier traces and for runs of short uploads. */
static void draw_phases(const uint64_t *t, uint64_t started, uint64_t sized,
                        uint64_t submitted) {
  /* Distinguish the window query, visibility and damage work, draw calls,
   * and the final driver check from the texture and vertex transfers. */
  frame_phase(12, started, sized);
  if (t[GPU_UPLOAD_START] < sized) {
    return; /* Forced redraw reused the previous frame's buffers. */
  }
  frame_phase(13, sized, t[GPU_UPLOAD_START]);
  frame_phase(14, t[GPU_VERTICES_READY], t[GPU_REGIONS_DRAWN]);
  frame_phase(15, t[GPU_REGIONS_DRAWN], submitted);
  frame_phase(3, t[GPU_UPLOAD_START], t[GPU_TEXTURES_READY]);
  frame_phase(4, t[GPU_TEXTURES_READY], t[GPU_VERTICES_READY]);
  frame_phase(5, t[GPU_UPLOAD_START], t[GPU_TABLE_MATCHED]);
  frame_phase(6, t[GPU_TABLE_MATCHED], t[GPU_OLD_RETIRED]);
  frame_phase(7, t[GPU_OLD_RETIRED], t[GPU_IMMEDIATE_READY]);
  frame_phase(8, t[GPU_IMMEDIATE_READY], t[GPU_TEXTURES_READY]);
  /* Distinguish a single slow allocation or refill from many small uploads
   * and from the final error check and release of CPU pixels. */
  frame_phase(9, t[GPU_CREATE_START], t[GPU_CREATE_END]);
  frame_phase(10, t[GPU_REFILL_START], t[GPU_REFILL_END]);
  frame_phase(11, t[GPU_TRANSFERS_DONE], t[GPU_TEXTURES_READY]);
}
#endif

static int picture_done(void *picture, double wait) {
  GLenum state =
      glClientWaitSync(picture, GL_SYNC_FLUSH_COMMANDS_BIT, (GLuint64)(wait * 1000000));
  return state != GL_TIMEOUT_EXPIRED;
}

static void picture_drop(void *picture) {
  glDeleteSync(picture);
}

void (*android_gpu_ask)(void);
int android_scene3d_gpu(void *, void *, unsigned, int, int) __attribute__((weak));
uint64_t android_scene3d_gpu_serial(void *) __attribute__((weak));
int android_scene3d_gpu_step(void) __attribute__((weak));
void android_scene3d_gpu_close(void) __attribute__((weak));
void android_scene3d_gpu_trim(void) __attribute__((weak));

static struct {
  pthread_mutex_t life, lock;
  ZxExecutor *executor;
  GpuScene *pending, *current;
  GpuScene *warm;
  int warm_queued;
#if ZIRAN_ANDROID_INPUT_TIMING
  uint64_t pending_input, current_input;
#endif
  int queued, finger_queued;
  double interval;
  GpuHold hold;
  int touched; /* the runtime has yet to handle a touch */
  GpuPace pace;
  GpuQueue queue;
  double prepared_swap;
  ANativeWindow *window;
  EGLDisplay display;
  EGLConfig config;
  EGLContext context;
  EGLSurface idle, surface;
  GpuRenderer *renderer;
  int ages, width, height;
#if ZIRAN_ANDROID_FRAME_TIMING
  int age, repair[4], repair_count, repair_pixels;
  uint64_t submitted_at;
  PFNEGLGETNEXTFRAMEIDANDROIDPROC next_id;
  PFNEGLGETFRAMETIMESTAMPSANDROIDPROC timestamps;
  struct {
    EGLuint64KHR id;
    uint64_t capture, swap;
  } pending_times[16];
  unsigned read_time, write_time;
#endif
  int asked; /* a new scene is on its way */
  int stepping;
  int presented_width, presented_height;
  int three_pending; /* render thread, reset for each window draw */
  PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC swap_damage;
  PFNEGLSETDAMAGEREGIONKHRPROC set_damage;
} gpu = {
    .life = PTHREAD_MUTEX_INITIALIZER,
    .lock = PTHREAD_MUTEX_INITIALIZER,
    .queue = {.done = picture_done, .drop = picture_drop, .clock = zx_executor_clock}};

static _Noreturn void fail(const char *message) {
  __android_log_print(ANDROID_LOG_FATAL, "ZX GPU", "%s (EGL 0x%x)", message,
                      eglGetError());
  abort();
}

static void release_window(int lost) {
  pthread_mutex_lock(&gpu.lock);
  gpu.presented_width = gpu.presented_height = 0;
  pthread_mutex_unlock(&gpu.lock);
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
  gpu.queue.behind = 0;
  if (gpu.context == EGL_NO_CONTEXT) {
    return;
  }
  if (lost) {
    gpu.queue.count = 0; /* gone with the context */
  } else {
    gpu_queue_clear(&gpu.queue);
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

static int extension(const char *list, const char *name) {
  size_t length = strlen(name);
  for (const char *at = list; at && (at = strstr(at, name)); at += length) {
    if ((at == list || at[-1] == ' ') && (at[length] == ' ' || at[length] == 0)) {
      return 1;
    }
  }
  return 0;
}

static int buffer_age(void *unused) {
  (void)unused;
  EGLint age = 0;
  if (!gpu.ages || gpu.surface == EGL_NO_SURFACE ||
      !eglQuerySurface(gpu.display, gpu.surface, EGL_BUFFER_AGE_EXT, &age)) {
    return 0;
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  gpu.age = age;
#endif
  return age;
}

static void damage_region(void *unused, const int rect[4], const int *rects,
                          int count) {
  (void)rect;
  (void)unused;
#if ZIRAN_ANDROID_FRAME_TIMING
  memcpy(gpu.repair, rect, sizeof gpu.repair);
  gpu.repair_count = count;
  gpu.repair_pixels = 0;
  for (int i = 0; i < count; i++) {
    gpu.repair_pixels += rects[4 * i + 2] * rects[4 * i + 3];
  }
#endif
  EGLint region[GPU_REPAIR_LIMIT * 4];
  for (int i = 0; i < count * 4; i++) {
    region[i] = rects[i];
  }
  /* Before the first swap the full back buffer is redrawn. EGL permits
   * only one damage declaration between swaps, even across retries. */
  if (gpu.presented_width && gpu.set_damage &&
      !gpu.set_damage(gpu.display, gpu.surface, region, count)) {
    fail("cannot set the GLES3 surface damage region");
  }
}

static int draw_three(void *user, void *frame, unsigned target, int w, int h) {
  int result = android_scene3d_gpu(user, frame, target, w, h);
  /* A second canvas can finish before the first. Never let it erase a miss. */
  gpu.three_pending |= result != GPU_THREE_COMPLETE;
  return result;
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
  const char *extensions = eglQueryString(gpu.display, EGL_EXTENSIONS);
  int partial = extension(extensions, "EGL_KHR_partial_update");
  gpu.ages = partial || extension(extensions, "EGL_EXT_buffer_age");
  gpu.set_damage =
      partial ? (PFNEGLSETDAMAGEREGIONKHRPROC)eglGetProcAddress("eglSetDamageRegionKHR")
              : NULL;
  gpu.swap_damage = NULL;
  if (extension(extensions, "EGL_KHR_swap_buffers_with_damage")) {
    gpu.swap_damage = (PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC)eglGetProcAddress(
        "eglSwapBuffersWithDamageKHR");
  } else if (extension(extensions, "EGL_EXT_swap_buffers_with_damage")) {
    gpu.swap_damage = (PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC)eglGetProcAddress(
        "eglSwapBuffersWithDamageEXT");
  }
  gpu.width = gpu.height = 0;
  char error[256];
  GpuRenderHost host = {.three = android_scene3d_gpu ? draw_three : NULL,
                        .three_serial = android_scene3d_gpu_serial,
                        .buffer_age = buffer_age,
                        .damage_region = damage_region};
  gpu.renderer = gpu_renderer_create(&host, error, sizeof error);
  if (!gpu.renderer) {
    fail(error);
  }
}

#if ZIRAN_ANDROID_FRAME_TIMING
/* SurfaceFlinger timestamps arrive after swap. Never wait for one or infer a
 * display time from a ready fence. IDs are scoped to this EGL surface. */
static void timestamp_setup(void) {
  gpu.read_time = gpu.write_time = 0;
  gpu.timestamps = NULL;
  if (extension(eglQueryString(gpu.display, EGL_EXTENSIONS),
                "EGL_ANDROID_get_frame_timestamps")) {
    gpu.next_id = (PFNEGLGETNEXTFRAMEIDANDROIDPROC)eglGetProcAddress(
        "eglGetNextFrameIdANDROID");
    PFNEGLGETFRAMETIMESTAMPSUPPORTEDANDROIDPROC supported =
        (PFNEGLGETFRAMETIMESTAMPSUPPORTEDANDROIDPROC)eglGetProcAddress(
            "eglGetFrameTimestampSupportedANDROID");
    if (gpu.next_id && supported &&
        supported(gpu.display, gpu.surface, EGL_DISPLAY_PRESENT_TIME_ANDROID) &&
        eglSurfaceAttrib(gpu.display, gpu.surface, EGL_TIMESTAMPS_ANDROID, EGL_TRUE)) {
      gpu.timestamps = (PFNEGLGETFRAMETIMESTAMPSANDROIDPROC)eglGetProcAddress(
          "eglGetFrameTimestampsANDROID");
    }
  }
  __android_log_print(ANDROID_LOG_INFO, "ZX_DISPLAY", "supported=%d",
                      gpu.timestamps != NULL);
}

static void timestamp_record(EGLuint64KHR id, uint64_t capture, uint64_t swap) {
  unsigned at = gpu.write_time++ % 16;
  gpu.pending_times[at].id = id;
  gpu.pending_times[at].capture = capture;
  gpu.pending_times[at].swap = swap;
  const EGLint name = EGL_DISPLAY_PRESENT_TIME_ANDROID;
  while (gpu.write_time != gpu.read_time) {
    at = gpu.read_time % 16;
    EGLnsecsANDROID value;
    if (!gpu.timestamps(gpu.display, gpu.surface, gpu.pending_times[at].id, 1, &name,
                        &value)) {
      value = EGL_TIMESTAMP_INVALID_ANDROID;
    }
    if (value == EGL_TIMESTAMP_PENDING_ANDROID && gpu.write_time - gpu.read_time < 16) {
      break;
    }
    __android_log_print(ANDROID_LOG_INFO, "ZX_DISPLAY",
                        "capture=%" PRIu64 " swap=%" PRIu64 " display=%" PRId64,
                        gpu.pending_times[at].capture, gpu.pending_times[at].swap,
                        (int64_t)value);
    gpu.read_time++;
  }
}
#endif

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
  gpu.width = gpu.height = 0;
#if ZIRAN_ANDROID_FRAME_TIMING
  timestamp_setup();
#endif
}

static void draw(void *unused);

/* Presents again through the queue, so a new scene still gets its turn. */
static void present_later(void) {
  pthread_mutex_lock(&gpu.lock);
  int queued = gpu.queued;
  gpu.queued = 1;
  pthread_mutex_unlock(&gpu.lock);
  if (!queued && zx_executor_submit(gpu.executor, (ZxTask){.run = draw})) {
    fail("render executor rejected a resized frame");
  }
}

static int present(int force) {
  if (!gpu.renderer || !gpu.current || gpu.surface == EGL_NO_SURFACE) {
    return 0;
  }
  if (!gpu_scene_usable(gpu.current)) {
    /* The window keeps what it shows until the pictures are there again. */
    if (!gpu.asked && android_gpu_ask) {
      gpu.asked = 1;
      android_gpu_ask();
    }
    return 0;
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t started = frame_now();
  gpu.age = 0;
  gpu.repair[2] = gpu.repair[3] = 0;
#endif
  EGLint width = 0, height = 0;
  if (!eglQuerySurface(gpu.display, gpu.surface, EGL_WIDTH, &width) ||
      !eglQuerySurface(gpu.display, gpu.surface, EGL_HEIGHT, &height)) {
    fail("cannot query the window surface size");
  }
  if (width != gpu.width || height != gpu.height) {
    gpu_renderer_viewport(gpu.renderer, width, height);
    gpu.width = width;
    gpu.height = height;
    force = 1;
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t sized = frame_now();
#endif
  gpu.three_pending = 0;
  int result = gpu_renderer_draw(gpu.renderer, gpu.current, 0, force || !gpu.presented_width);
  if (result < 0) {
    fail(gpu_renderer_error(gpu.renderer));
  }
  if (!result) {
    return 1;
  }
  if (!gpu.presented_width && gpu.three_pending) {
    /* Decode, shader and upload completion each schedule their own retry.
     * No wait on the UI thread. A replacement scene without a canvas can
     * present immediately. Do not count an unswapped buffer as damage history. */
    gpu_renderer_forget(gpu.renderer);
    glFlush();
    return 1;
  }
  int rect[4];
#if ZIRAN_ANDROID_INPUT_TIMING
  uint64_t input_swap_start = gpu.current_input ? android_input_now() : 0;
#endif
#if ZIRAN_ANDROID_FRAME_TIMING
  EGLuint64KHR id = 0;
  int query = gpu.timestamps && gpu.next_id(gpu.display, gpu.surface, &id);
  uint64_t swap_start = frame_now();
#endif
  EGLBoolean shown =
      gpu.swap_damage && gpu_renderer_damage(gpu.renderer, rect)
          ? gpu.swap_damage(gpu.display, gpu.surface,
                            (const EGLint[]){rect[0], rect[1], rect[2], rect[3]}, 1)
          : eglSwapBuffers(gpu.display, gpu.surface);
#if ZIRAN_ANDROID_INPUT_TIMING
  uint64_t input_swap_end = gpu.current_input ? android_input_now() : 0;
#endif
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t completed = frame_now();
  /* Keep the established ZX_FRAME record intact. A slide can remain visible
   * after input ends, and a later scrollbar fade is a separate animation. */
  if (shown) {
    /* Damage describes visible changes. The back buffer may also need
     * repairs from intervening swaps. Correlate both at the same return. */
    if (gpu.repair[2] > 0 && gpu.repair[3] > 0) {
      __android_log_print(ANDROID_LOG_INFO, "ZX_REPAIR",
                          "ZX_REPAIR\t%" PRIu64 "\t%d\t%d\t%d\t%d\t%d", completed,
                          gpu.age, gpu.repair[0], gpu.repair[1], gpu.repair[2],
                          gpu.repair[3]);
      __android_log_print(ANDROID_LOG_INFO, "ZX_REPAIR",
                          "ZX_REGIONS\t%" PRIu64 "\t%d\t%d", completed,
                          gpu.repair_count, gpu.repair_pixels);
    }
    /* Report after swapping so logcat cannot delay submission. */
    if (query) {
      timestamp_record(id, gpu.current->capture_id, completed);
    }
    draw_phases(gpu_renderer_upload_times(gpu.renderer), started, sized, swap_start);
    int sliding = 0, fading = 0, lists = 0;
    int offset = -1, least = -1, most = -1;
    const GpuScene *scene = gpu.current;
    for (size_t i = 0; i < scene->motion_count; i++) {
      const GpuMotion *motion = &scene->motions[i];
      sliding |= !!(motion->owners & (UINT64_C(1) << APP_GLIDE_OWNER));
      /* Never attribute a thumb or a second list to the same offset. */
      if (motion->axis) {
        lists++;
        offset = motion->offset - (int)lroundf(motion->now.transform[motion->axis]);
        least = motion->least;
        most = motion->most;
        /* ZX_PHASE 2 marks the sampled interval when the renderer reaches
         * its last pose. Correlate with the following swap by log order. */
        if (!motion->follows && motion->count > 1) {
          const AppPose *poses = scene->poses + motion->pose;
          double last = poses[motion->count - 1].time;
          if (gpu.pace.shown >= last && last > poses[0].time && poses[0].time > 0) {
            __android_log_print(ANDROID_LOG_INFO, "ZX_PHASE", "ZX_PHASE\t2\t%.0f\t%.0f",
                                poses[0].time * 1e6, last * 1e6);
          }
        }
      }
    }
    for (size_t i = 0; i < scene->fade_count; i++) {
      const GpuFade *fade = &scene->fades[i];
      fading |= fade->out && fade->opacity < 1;
    }
    __android_log_print(ANDROID_LOG_INFO, "ZX_SCROLL",
                        "ZX_SCROLL\t%" PRIu64 "\t%" PRIu64 "\t%d\t%d\t%" PRIu64
                        "\t%d\t%d\t%d\t%" PRIu64,
                        started, completed, sliding, fading, swap_start,
                        lists == 1 ? offset : -1, lists == 1 ? least : -1,
                        lists == 1 ? most : -1, scene->capture_id);
  }
  if (gpu_renderer_damage(gpu.renderer, rect)) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_DAMAGE",
                        "ZX_DAMAGE\t%" PRIu64 "\t%d\t%d\t%d\t%d", completed, rect[0],
                        rect[1], rect[2], rect[3]);
  }
  __android_log_print(ANDROID_LOG_INFO, "ZX_FRAME",
                      "ZX_FRAME\t%" PRIu64 "\t%" PRIu64 "\t%d", started, completed,
                      shown ? 1 : -1);
#endif
#if ZIRAN_ANDROID_INPUT_TIMING
  android_input_swap(gpu.current_input, input_swap_start, input_swap_end,
                     shown ? 1 : -1);
#endif
  if (shown) {
    GLsync picture = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (picture) {
      gpu_queue_add(&gpu.queue, picture);
    }
    pthread_mutex_lock(&gpu.lock);
    gpu.presented_width = width;
    gpu.presented_height = height;
    pthread_mutex_unlock(&gpu.lock);
    /* EGL may report a new window size only after the swap, with no frame to follow.
       A surface lost by now is replaced through android_gpu_surface(). */
    EGLint next_width, next_height;
    if (eglQuerySurface(gpu.display, gpu.surface, EGL_WIDTH, &next_width) &&
        eglQuerySurface(gpu.display, gpu.surface, EGL_HEIGHT, &next_height) &&
        (next_width != width || next_height != height)) {
      present_later();
    }
  }
  if (!shown) {
    if (eglGetError() != EGL_CONTEXT_LOST) {
      fail("cannot present the GLES3 surface");
    }
    ANativeWindow *window = gpu.window;
    gpu.window = NULL;
    destroy_context(1);
    create_context();
    gpu.window = window;
    bind_window();
    present(1);
  }
  return 1;
}

enum { STEP_TIME = 8 };

/* Uploads for a while, or one part only when the next scene waits. */
static void step(void *unused) {
  (void)unused;
  double end = zx_executor_clock() + STEP_TIME;
  int more, queued;
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t start = frame_now();
#endif
  do {
    more = android_scene3d_gpu_step();
    glFlush();
    pthread_mutex_lock(&gpu.lock);
    queued = gpu.queued;
    pthread_mutex_unlock(&gpu.lock);
  } while (more && !queued && zx_executor_clock() < end);
#if ZIRAN_ANDROID_FRAME_TIMING
  __android_log_print(ANDROID_LOG_INFO, "ZX_MODEL",
                      "stage=upload start=%" PRIu64 " end=%" PRIu64 " more=%d",
                      start, frame_now(), more);
#endif
  gpu.stepping = 0;
  if (more) {
    android_gpu_unfinished();
  } else if (gpu.context != EGL_NO_CONTEXT) {
    present(1);
  }
}

static void programs_ready(void *unused) {
  (void)unused;
  present(1);
}

/* The shader worker is joined in destroy_context, before the executor goes
 * away. Never wait on gpu.life here: the thread closing the window may hold it. */
int android_gpu_programs_ready(void) {
  return !zx_executor_submit(gpu.executor, (ZxTask){.run = programs_ready});
}

void android_gpu_unfinished(void) {
  if (!gpu.stepping) {
    gpu.stepping = 1;
    if (zx_executor_submit(gpu.executor, (ZxTask){.run = step})) {
      fail("render executor rejected the textures of a scene");
    }
  }
}

/* ZX_PHASE 1 measures time blocked before taking the next scene or pose.
 * Ignore sub-millisecond checks to keep logging out of ordinary frames. */
static void wait_for_gpu(void) {
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t start = frame_now();
#endif
  gpu_queue_wait(&gpu.queue, gpu.pace.interval);
#if ZIRAN_ANDROID_FRAME_TIMING
  frame_phase(1, start, frame_now());
#endif
}

static void late(void *unused);

static void prepare_tiles(double due) {
  if (!due || !gpu.queue.count || gpu.queue.behind) {
    return;
  }
  double swap = gpu.queue.times[gpu.queue.count - 1];
  if (gpu.prepared_swap == swap) {
    return;
  }
  gpu.prepared_swap = swap;
  /* Start transfers only in the first two milliseconds after presenting. Leave
   * half a tick free and check for new work between transfers. */
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t starts[4], ends[4];
  int count = 0;
#endif
  double until = swap + 2;
  for (int i = 0; i < 4; i++) {
    double now = zx_executor_clock();
    if (now >= until || now + gpu.pace.interval * .5 >= due) {
      break;
    }
    pthread_mutex_lock(&gpu.lock);
    int busy = gpu.queued || gpu.finger_queued || gpu.touched;
    pthread_mutex_unlock(&gpu.lock);
    if (busy) {
      break;
    }
    GpuImage *tile = gpu_picture_ready_tile();
#if ZIRAN_ANDROID_FRAME_TIMING
    starts[count] = frame_now();
#endif
    int prepared;
    if (tile) {
      prepared = gpu_renderer_prepare_tile(gpu.renderer, tile);
      gpu_image_release(tile);
    } else {
      prepared = gpu_renderer_prepare_reveal(gpu.renderer, gpu.current,
                                             gpu.pace.shown + 2 * gpu.pace.interval);
    }
    if (!prepared) {
      break;
    }
#if ZIRAN_ANDROID_FRAME_TIMING
    ends[count++] = frame_now();
#endif
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  for (int i = 0; i < count; i++) {
    if (starts[i] && ends[i] > starts[i]) {
      __android_log_print(ANDROID_LOG_INFO, "ZX_PHASE",
                          "ZX_PHASE\t16\t%" PRIu64 "\t%" PRIu64, starts[i], ends[i]);
    }
  }
#endif
}

/* Look again when the next scene is late while views move. */
static void watch(const GpuHold *hold) {
  double due = gpu.surface == EGL_NO_SURFACE
                   ? 0
                   : gpu_pace_after_swap(&gpu.pace, gpu.current, hold, &gpu.queue);
  zx_executor_alarm(gpu.executor, due, late, NULL);
  prepare_tiles(due);
}

static void late(void *unused) {
  (void)unused;
  wait_for_gpu();
  pthread_mutex_lock(&gpu.lock);
  GpuHold hold = gpu.hold;
  int queued = gpu.queued;
  pthread_mutex_unlock(&gpu.lock);
  if (queued) {
    return; /* the scene has just come */
  }
  if (gpu_pace_due(&gpu.pace, gpu.current, zx_executor_clock(), &hold)) {
    present(0);
  }
  watch(&hold);
}

/* Draws the scene of a page nobody sees yet, offscreen. A failure only drops
 * what the warm draw built: the visit then pays the work again. */
static void warm(void *unused) {
  (void)unused;
  pthread_mutex_lock(&gpu.lock);
  GpuScene *scene = gpu.warm;
  gpu.warm = NULL;
  gpu.warm_queued = 0;
  pthread_mutex_unlock(&gpu.lock);
  if (!scene) {
    return;
  }
  EGLint width = 0, height = 0;
  if (gpu.surface == EGL_NO_SURFACE || !gpu.renderer ||
      !eglQuerySurface(gpu.display, gpu.surface, EGL_WIDTH, &width) ||
      !eglQuerySurface(gpu.display, gpu.surface, EGL_HEIGHT, &height) || width <= 0 ||
      height <= 0) {
    gpu_scene_destroy(scene);
    return;
  }
  gpu_renderer_viewport(gpu.renderer, width, height);
  int result = gpu_renderer_warm(gpu.renderer, scene);
  if (result < 0) {
    gpu_renderer_forget(gpu.renderer);
  }
  gpu_scene_destroy(scene);
  gpu_renderer_sweep(gpu.renderer);
}

void android_gpu_warm(GpuScene *scene) {
  if (!scene) {
    return;
  }
  pthread_mutex_lock(&gpu.life);
  if (!gpu.executor) {
    gpu_scene_destroy(scene);
    pthread_mutex_unlock(&gpu.life);
    return;
  }
  pthread_mutex_lock(&gpu.lock);
  GpuScene *old = gpu.warm;
  gpu.warm = scene;
  int queued = gpu.warm_queued;
  gpu.warm_queued = 1;
  pthread_mutex_unlock(&gpu.lock);
  if (!queued && zx_executor_submit(gpu.executor, (ZxTask){.run = warm})) {
    pthread_mutex_lock(&gpu.lock);
    gpu.warm = NULL;
    gpu.warm_queued = 0;
    pthread_mutex_unlock(&gpu.lock);
    gpu_scene_destroy(scene);
    __android_log_print(ANDROID_LOG_WARN, "ZX GPU", "cannot warm the prepared page");
  } else {
    /* A queued task takes the newest scene when it runs. */
    gpu_scene_destroy(old);
  }
  pthread_mutex_unlock(&gpu.life);
}

static void draw(void *unused) {
  (void)unused;
  wait_for_gpu();
  pthread_mutex_lock(&gpu.lock);
  GpuScene *next = gpu.pending;
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t queued_at = gpu.submitted_at;
#endif
#if ZIRAN_ANDROID_INPUT_TIMING
  uint64_t next_input = gpu.pending_input;
  gpu.pending_input = 0;
#endif
  gpu.pending = NULL;
  gpu.queued = 0;
  gpu.pace.interval = gpu.interval;
  GpuHold hold = gpu.hold;
  pthread_mutex_unlock(&gpu.lock);
  if (!next) {
    present(0);
    return;
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  __android_log_print(ANDROID_LOG_INFO, "ZX_QUEUE",
                      "capture=%" PRIu64 " queued=%" PRIu64 " taken=%" PRIu64,
                      next->capture_id, queued_at, frame_now());
#endif
  GpuScene *old = gpu.current;
  gpu.current = next;
  gpu.asked = 0;
#if ZIRAN_ANDROID_INPUT_TIMING
  gpu.current_input = next_input;
#endif
  if (gpu_pace_scene(&gpu.pace, next, &hold) && !present(0) && gpu.renderer) {
    gpu_renderer_forget(gpu.renderer);
  }
  gpu_scene_destroy(old);
  gpu_renderer_sweep(gpu.renderer);
  watch(&hold);
}

static void open_window(void *window) {
  if (gpu.context == EGL_NO_CONTEXT) {
    create_context();
  }
  release_window(0);
  zx_executor_alarm(gpu.executor, 0, late, NULL);
  gpu.window = window;
  if (gpu.window) {
    bind_window();
    present(1);
  } else {
    gpu_renderer_trim(gpu.renderer);
  }
}

/* Android has it from 8.0, and this from 9 on. */
int mallopt(int, int) __attribute__((weak));

/* Gives freed memory back at once. An idle program would keep it. */
static void purge(void) {
  if (mallopt) {
    mallopt(M_PURGE, 0);
  }
}

static void settle(void *unused) {
  (void)unused;
  if (android_scene3d_gpu_trim && gpu.context != EGL_NO_CONTEXT) {
    android_scene3d_gpu_trim();
  }
  purge();
}

static void trim(void *unused) {
  gpu_renderer_trim(gpu.renderer);
  settle(unused);
}

static void close_all(void *unused) {
  (void)unused;
  destroy_context(0);
  gpu_scene_destroy(gpu.current);
  gpu.current = NULL;
  gpu_scene_destroy(gpu.warm);
  gpu.warm = NULL;
  gpu.warm_queued = 0;
#if ZIRAN_ANDROID_INPUT_TIMING
  gpu.current_input = 0;
#endif
}

static ZxExecutor *executor(void) {
  if (!gpu.executor) {
    ZxExecutorConfig config = {.workers = 1, .capacity = 6, .name = "zx-gpu"};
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

void android_gpu_submit(GpuScene *scene
#if ZIRAN_ANDROID_INPUT_TIMING
                        ,
                        uint64_t input_frame
#endif
) {
#if ZIRAN_ANDROID_INPUT_TIMING
  uint64_t submitted = input_frame ? android_input_now() : 0;
#endif
  pthread_mutex_lock(&gpu.life);
  ZxExecutor *render = executor();
  pthread_mutex_lock(&gpu.lock);
  GpuScene *old = gpu.pending;
#if ZIRAN_ANDROID_INPUT_TIMING
  uint64_t old_input = gpu.pending_input;
  uint64_t dropped = old_input ? android_input_now() : 0;
  gpu.pending_input = input_frame;
#endif
#if ZIRAN_ANDROID_FRAME_TIMING
  uint64_t replaced_at = gpu.submitted_at;
  uint64_t now = gpu.submitted_at = frame_now();
#endif
  gpu.pending = scene;
  gpu.hold.owners = gpu.touched ? gpu.hold.owners & UINT64_C(1) << APP_GLIDE_OWNER : 0;
  int queued = gpu.queued;
  gpu.queued = 1;
  pthread_mutex_unlock(&gpu.lock);
#if ZIRAN_ANDROID_FRAME_TIMING
  if (old) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_QUEUE",
                        "capture=%" PRIu64 " queued=%" PRIu64 " dropped=%" PRIu64,
                        old->capture_id, replaced_at, now);
  }
#endif
  gpu_scene_destroy(old);
  if (!queued && zx_executor_submit(render, (ZxTask){.run = draw})) {
    fail("render executor rejected a frame");
  }
  pthread_mutex_unlock(&gpu.life);
  android_input_submit(input_frame, submitted);
  android_input_drop(old_input, dropped);
}

void android_gpu_trim(void) {
  pthread_mutex_lock(&gpu.life);
  if (gpu.executor && zx_executor_call(gpu.executor, trim, NULL)) {
    fail("render executor rejected a trim");
  }
  pthread_mutex_unlock(&gpu.life);
}

void android_gpu_settle(void) {
  pthread_mutex_lock(&gpu.life);
  if (gpu.executor && zx_executor_submit(gpu.executor, (ZxTask){.run = settle})) {
    fail("render executor rejected a trim");
  }
  pthread_mutex_unlock(&gpu.life);
}

void android_gpu_interval(double milliseconds) {
  pthread_mutex_lock(&gpu.lock);
  gpu.interval = milliseconds;
  pthread_mutex_unlock(&gpu.lock);
}

void android_gpu_hold_glide(double time) {
  pthread_mutex_lock(&gpu.lock);
  gpu_hold_add(&gpu.hold, APP_GLIDE_OWNER, time);
  gpu.touched = 1;
  pthread_mutex_unlock(&gpu.lock);
}

static void finger_moved(void *unused) {
  (void)unused;
  pthread_mutex_lock(&gpu.lock);
  gpu.finger_queued = 0;
  GpuHold hold = gpu.hold;
  pthread_mutex_unlock(&gpu.lock);
  if (gpu.current) {
    watch(&hold);
  }
}

void android_gpu_finger(const GpuFinger *now) {
  pthread_mutex_lock(&gpu.life);
  pthread_mutex_lock(&gpu.lock);
  GpuFinger *finger = gpu.hold.finger;
  int changed = finger->gesture != now->gesture;
  if (changed) {
    finger[1] = finger[0];
    finger[1].stopped = now->time;
  }
  int update = changed || !finger->released;
  if (update) {
    finger[0] = *now;
  }
  /* A pending scene or finger callback will read the latest state under
   * this lock. A burst of moves must leave room for the next scene. */
  if (update && gpu.executor && !gpu.pending && !gpu.finger_queued) {
    gpu.finger_queued =
        !zx_executor_submit(gpu.executor, (ZxTask){.run = finger_moved});
  }
  pthread_mutex_unlock(&gpu.lock);
  pthread_mutex_unlock(&gpu.life);
#if ZIRAN_ANDROID_FRAME_TIMING
  if (changed || (update && now->released)) {
    __android_log_print(ANDROID_LOG_INFO, "ZX_SCROLL", "ZX_TOUCH\t%d\t%d\t%" PRIu64,
                        now->gesture, !!now->released, frame_now());
  }
#endif
}

void android_gpu_touch_done(void) {
  pthread_mutex_lock(&gpu.lock);
  gpu.touched = 0;
  pthread_mutex_unlock(&gpu.lock);
}

double android_gpu_hold(int owner) {
  pthread_mutex_lock(&gpu.lock);
  double time = zx_executor_clock();
  gpu_hold_add(&gpu.hold, owner, time);
  pthread_mutex_unlock(&gpu.lock);
  return time;
}

int android_gpu_presented(int width, int height) {
  pthread_mutex_lock(&gpu.lock);
  int ready = width > 0 && height > 0 && gpu.presented_width == width &&
              gpu.presented_height == height;
  pthread_mutex_unlock(&gpu.lock);
  return ready;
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
  gpu_scene_destroy(gpu.warm);
  gpu.warm = NULL;
  gpu.warm_queued = 0;
#if ZIRAN_ANDROID_INPUT_TIMING
  uint64_t old_input = gpu.pending_input;
  uint64_t dropped = old_input ? android_input_now() : 0;
  gpu.pending_input = 0;
#endif
  gpu.queued = gpu.finger_queued = 0;
  pthread_mutex_unlock(&gpu.life);
  android_input_drop(old_input, dropped);
}
