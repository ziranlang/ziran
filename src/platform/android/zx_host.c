/* Android's platform widgets and Canvas host the same checked ZX UI as X11. */
#include "../gpu/premultiply.h"
#include <android/api-level.h>
#include <android/asset_manager_jni.h>
#include <android/bitmap.h>
#include <android/configuration.h>
#include <android/looper.h>
#include <jni.h>
#include <pthread.h>
#include <assert.h>
#include "../../../modules/host/android.h"
#include "ui/text_layout.h"
#include "ui/radial_gauge.h"
#include <math.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <unistd.h>
#include "../../zx/html_missing.h"
#include "../../zx/frames.h"
#include "../../zx/ui.h"
#include "../../zx/image.h"
#include "../../zx/picture_file.h"
#include "../../accessibility.h"
#include "../../zx/ui/access_actions.h"
#include "../../zx/ui/native_views.h"
#include "../../platform.h"
#include "../../ui/text_input.h"
#include "../../ui/tree.h"
#include "../../ui/select.h"
#include "../../ui/scroll.h"
#include "../../ui/css/border.h"
#include "svg.h"
#include "tiny_png.h"
#ifdef ZIRAN_ANDROID_AVIF
#include "../../../modules/avif/decode.h"
#include <avif/avif.h>
#endif
#include "text_mask.h"
#include "gpu.h"
#include "../gpu/pictures.h"
#include "../../ui/svg.h"
#ifdef ZIRAN_ANDROID_RUNNER
#include "zx/launch.h"
#include "zx/image.h"
#include "platform/launch_json.h"
#endif

/* Opt in at native compile time; disabled builds make no timing calls. */
#ifndef ZIRAN_ANDROID_STARTUP_TIMING
#define ZIRAN_ANDROID_STARTUP_TIMING 0
#endif
#if ZIRAN_ANDROID_STARTUP_TIMING && !defined(ZIRAN_ANDROID_RUNNER)
#include <android/log.h>
#include <time.h>
static double startup_begin, startup_previous;

static double startup_now(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec * 1000.0 + now.tv_nsec / 1000000.0;
}

static void startup_mark(const char *phase) {
  double now = startup_now();
  __android_log_print(ANDROID_LOG_INFO, "ZXStartup", "%s phase_ms=%.3f total_ms=%.3f",
                      phase, now - startup_previous, now - startup_begin);
  startup_previous = now;
}

#define STARTUP_BEGIN() (startup_begin = startup_previous = startup_now())
#define STARTUP_MARK(phase) startup_mark(phase)
#else
#define STARTUP_BEGIN() ((void)0)
#define STARTUP_MARK(phase) ((void)0)
#endif

/* Supplied only by the Three Android native provider. */
void *android_scene3d_capture(JNIEnv *, const AppImage *) __attribute__((weak));
void android_scene3d_release(void *) __attribute__((weak));
void android_scene3d_capture_reset(void) __attribute__((weak));
int android_scene3d_decoding(void) __attribute__((weak));
int android_scene3d_ready(void) __attribute__((weak));
void android_scene3d_window(int open) __attribute__((weak));
void android_scene3d_trim(void) __attribute__((weak));
int android_scene3d_page(int canvases) __attribute__((weak));

static ZxRuntime machine;
static pthread_t runtime_owner;
#if ZIRAN_ANDROID_INPUT_TIMING
static AndroidInputTiming input_timing;
#endif

static void assert_runtime_owner(void) {
  assert(pthread_equal(pthread_self(), runtime_owner));
}

static char system_locale[32];

static void prepare_locale(AAssetManager *manager) {
  system_locale[0] = 0;
  AConfiguration *configuration = AConfiguration_new();
  if (!configuration) {
    zx_error("cannot read the Android locale");
  }
  char language[2], country[2];
  AConfiguration_fromAssetManager(configuration, manager);
  AConfiguration_getLanguage(configuration, language);
  AConfiguration_getCountry(configuration, country);
  if (language[0] && language[1]) {
    system_locale[0] = language[0];
    system_locale[1] = language[1];
    size_t at = 2;
    if (country[0] && country[1]) {
      system_locale[at++] = '-';
      system_locale[at++] = country[0];
      system_locale[at++] = country[1];
    }
    system_locale[at] = 0;
  }
  AConfiguration_delete(configuration);
  machine.locale = system_locale;
}

static int started_view;
static JNIEnv *jni;
static jobject activity;
static jclass activity_class;
static const App *scene;
// Bounds are paint indices, never pointers into a live image provider.
static unsigned scene_generation;
static jmethodID measure, font_metrics, invalidate, label, clipped_label;
static jmethodID wake_decoder, decode_picture, draw_svg, draw_counter;
static jmethodID picture_available, picture_configure, picture_enter;
static jmethodID playback_configure, screen_on, accessibility_enabled, sample_tilt;
static ZxValue picture_callback, picture_action;
static ZxValue playback_callback;
static ZxRoots picture_callback_root, picture_action_root;
static ZxRoots playback_callback_root;
static int picture_enabled;

static ZxPagePreloads page_preloads;
static int refresh_page_preloads;
static unsigned input_modifiers;
static int dispatching_frame;
static int wake_queue = -1, wake_pending;
static jmethodID schedule_wake;
void zx_data_prepare(ZxRuntime *);
void zx_host_prepare(ZxRuntime *);
void zx_native_bind(ZxRuntime *);

#if !defined(ZIRAN_ANDROID_RUNNER) || defined(ZIRAN_ANDROID_APP_RUNNER)
/* A resident image reads the asset in place until the runtime closes. */
static AAsset *packaged_image;

static void release_packaged_image(const unsigned char *bytes, size_t size) {
  (void)bytes;
  (void)size;
  AAsset_close(packaged_image);
  packaged_image = NULL;
}

static void load_packaged_image(ZxRuntime *runtime, AAssetManager *manager) {
  AAsset *asset = AAssetManager_open(manager, "app.zx", AASSET_MODE_BUFFER);
  if (!asset) {
    zx_error("missing checked app.zx asset");
  }
  off_t length = AAsset_getLength(asset);
  if (length < 8 || length > 64 * 1024 * 1024) {
    AAsset_close(asset);
    zx_error("invalid ZX asset size");
  }
  const unsigned char *bytes = AAsset_getBuffer(asset);
  if (!bytes) {
    AAsset_close(asset);
    zx_error("cannot access ZX asset buffer");
  }
  STARTUP_MARK("asset_buffer");
  /* The header is checked here and each function body before its first call.
   * An application starts without decoding the functions it does not use. */
  packaged_image = asset;
  runtime->program.mapped = bytes;
  runtime->program.mapped_size = (size_t)length;
  runtime->program.release_image = release_packaged_image;
  zx_load_resident(runtime, bytes, (size_t)length, NULL);
  STARTUP_MARK("image_validate_decode");
#ifndef ZIRAN_ANDROID_RUNNER
  zx_native_bind(runtime);
  STARTUP_MARK("native_bind");
#endif
}
#endif

static jstring java_text(const char *s) {
  ZxValue text = zx_utf8(&machine, s);
  return (*jni)->NewString(jni, text.heap->text, (jsize)text.heap->length);
}

static jmethodID find_word;

static int dictionary_word(const char *value, size_t cursor, size_t *start,
                           size_t *end) {
  jstring text = java_text(value);
  jintArray found = (*jni)->CallObjectMethod(jni, activity, find_word, text,
                                             (jint)text_input_utf16(value, cursor));
  jint ends[2];
  (*jni)->GetIntArrayRegion(jni, found, 0, 2, ends);
  (*jni)->DeleteLocalRef(jni, found);
  (*jni)->DeleteLocalRef(jni, text);
  *start = text_input_byte(value, (size_t)ends[0]);
  *end = text_input_byte(value, (size_t)ends[1]);
  return 1;
}

static ZxValue from_java(jstring s) {
  const jchar *text = (*jni)->GetStringChars(jni, s, NULL);
  ZxValue value = zx_string(&machine, text, (size_t)(*jni)->GetStringLength(jni, s));
  (*jni)->ReleaseStringChars(jni, s, text);
  return value;
}

#include "locale.h"

/* Layout measures the same short labels on several passes, then Canvas draws
 * them. Keep bounded copies, never pointers into a previous layout's pool. */
enum { TEXT_SLOTS = 256, FONT_SLOTS = 32, LABEL_BYTES = 96 };

typedef struct {
  float size, spacing;
  int weight, italic, width;
} LabelWidth;

typedef struct {
  char bytes[LABEL_BYTES];
  jstring string;
  int measured;
  uint32_t used;
  LabelWidth widths[2];
} Label;

static Label labels[TEXT_SLOTS];
static uint32_t label_clock;

static struct {
  float size;
  int valid, weight, italic, value;
  PlatformFontMetrics metrics;
} heights[FONT_SLOTS];

static Label *short_label(const char *s) {
  uint32_t hash = 2166136261u;
  int ascii = 1;
  size_t n = 0;
  for (; s[n]; n++) {
    if (n == LABEL_BYTES - 1) {
      return NULL;
    }
    unsigned char c = (unsigned char)s[n];
    hash = (hash ^ c) * 16777619u;
    ascii &= c < 128;
  }
  /* A full probe range can contain cold labels left over from startup.
   * Replace the oldest one so two visible labels sharing a home slot do
   * not repeatedly evict each other. Unsigned age wraps with the clock. */
  uint32_t now = ++label_clock;
  Label *entry = &labels[hash % TEXT_SLOTS];
  unsigned step = (hash >> 16) | 1u;
  for (unsigned offset = 0; offset < 4; offset++) {
    Label *candidate = &labels[(hash + offset * step) % TEXT_SLOTS];
    if (!candidate->string) {
      entry = candidate;
      break;
    }
    if (!strcmp(candidate->bytes, s)) {
      candidate->used = now;
      return candidate;
    }
    if (now - candidate->used > now - entry->used) {
      entry = candidate;
    }
  }
  jstring local = ascii ? (*jni)->NewStringUTF(jni, s) : java_text(s);
  if (!local) {
    zx_error("cannot allocate Android label");
  }
  if (entry->string) {
    (*jni)->DeleteGlobalRef(jni, entry->string);
  }
  entry->string = (*jni)->NewGlobalRef(jni, local);
  (*jni)->DeleteLocalRef(jni, local);
  if (!entry->string) {
    zx_error("cannot retain Android label");
  }
  memcpy(entry->bytes, s, n + 1);
  entry->used = now;
  entry->measured = 0;
  return entry;
}

/* Borrow short_label's global reference for the synchronous Canvas call. Only
 * long strings allocate a local reference. Finish measurement before borrowing
 * so a later label lookup cannot evict the entry mid-draw. */
static jstring draw_text(const char *s, jstring *local) {
  Label *entry = short_label(s);
  *local = entry ? NULL : java_text(s);
  return entry ? entry->string : *local;
}

/* All text has the one font that ZxActivity draws. */
void platform_use_fonts(const App *scene) {
  (void)scene;
}

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *s) {
  (void)font;
  italic = italic != 0;
  Label *entry = short_label(s);
  if (entry) {
    // A destination name often appears both in the tab bar and in the page.
    for (int i = 0; i < entry->measured; i++) {
      const LabelWidth *cached = &entry->widths[i];
      if (cached->size == size && cached->weight == weight &&
          cached->italic == italic && cached->spacing == spacing) {
        return cached->width;
      }
    }
    int width = (*jni)->CallIntMethod(jni, activity, measure, entry->string, size,
                                      weight, italic, spacing);
    if (entry->measured) {
      entry->widths[1] = entry->widths[0];
    }
    entry->widths[0] = (LabelWidth){size, spacing, weight, italic, width};
    entry->measured = entry->measured ? 2 : 1;
    return width;
  }
  jstring text = java_text(s);
  int width = (*jni)->CallIntMethod(jni, activity, measure, text, size, weight, italic,
                                    spacing);
  (*jni)->DeleteLocalRef(jni, text);
  return width;
}

static size_t font_slot(float size, int weight, int italic) {
  /* Integer sizes four pixels apart used to share one slot. Mix the whole
   * pixels into the low bits and probe before making another JNI call. */
  unsigned eighths = (unsigned)(size * 8);
  unsigned hash = (eighths ^ (eighths >> 3)) + (unsigned)weight * 7u + (unsigned)italic;
  size_t i = hash % FONT_SLOTS;
  for (unsigned offset = 0; offset < 4; offset++) {
    size_t slot = (hash + offset) % FONT_SLOTS;
    if (!heights[slot].valid) {
      i = slot;
      break;
    }
    if (heights[slot].size == size && heights[slot].weight == weight &&
        heights[slot].italic == italic) {
      return slot;
    }
  }
  jint got[4];
  jintArray all =
      (*jni)->CallObjectMethod(jni, activity, font_metrics, size, weight, italic);
  (*jni)->GetIntArrayRegion(jni, all, 0, 4, got);
  (*jni)->DeleteLocalRef(jni, all);
  heights[i].value = got[0];
  heights[i].metrics = (PlatformFontMetrics){got[1], got[1], got[2], got[3]};
  heights[i].size = size;
  heights[i].weight = weight;
  heights[i].italic = italic;
  heights[i].valid = 1;
  return i;
}

int platform_text_height(int font, float size, int weight, int italic) {
  (void)font;
  return heights[font_slot(size, weight, italic)].value;
}

PlatformFontMetrics platform_font_metrics(int font, float size, int weight,
                                          int italic) {
  (void)font;
  return heights[font_slot(size, weight, italic)].metrics;
}

void platform_window_options(const PlatformWindowOptions *options) {
  (void)options;
}

int platform_monitor_bounds(int *x, int *y, int *width, int *height) {
  (void)x;
  (void)y;
  (void)width;
  (void)height;
  return 0;
}

int platform_window_bounds(int x, int y, int width, int height) {
  (void)x;
  (void)y;
  (void)width;
  (void)height;
  return 0;
}

int platform_open(const App *app) {
  scene = app;
  return 1;
}

int platform_apply(const App *app) {
  scene = app;
  scene_generation++;
  android_input_publish(&input_timing);
  return 0;
}

void platform_redraw(const App *app) {
  scene = app;
  if (!dispatching_frame) {
    (*jni)->CallVoidMethod(jni, activity, invalidate);
  }
}

double platform_hold(int owner) {
  return android_gpu_hold(owner);
}

void platform_close(void) {
  scene = NULL;
}

int platform_dropped(const char *out[], int max) {
  (void)out;
  (void)max;
  return 0;
}

int platform_poll(int timeout, int *x, int *y, unsigned long *key, char *text,
                  int capacity) {
  (void)timeout;
  (void)x;
  (void)y;
  (void)key;
  (void)text;
  (void)capacity;
  return 0; /* Android dispatches events on its UI thread. */
}

unsigned platform_modifiers(void) {
  return input_modifiers;
}

const char *platform_text_input(void) {
  return "";
}

/* System EditText owns the IME, so no in-flight composition reaches here. */
const char *platform_composition_text(void) {
  return "";
}

int platform_composition_caret(int *caret, int *start, int *end) {
  if (caret) {
    *caret = -1;
  }
  if (start) {
    *start = -1;
  }
  if (end) {
    *end = -1;
  }
  return 0;
}

/* System EditText handles these operations without going through X11's editor. */
void platform_clipboard_write(const char *text) {
  (void)text;
  zx_error("Android clipboard is owned by the system text editor");
}

void platform_clipboard_read(void) {
  zx_error("Android clipboard is owned by the system text editor");
}

const char *platform_clipboard_text(void) {
  return "";
}

static ZxValue window_tilt(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  jint pair = activity ? (*jni)->CallIntMethod(jni, activity, sample_tilt) : 0;
  ZxValue keys[] = {zx_utf8(r, "x"), zx_utf8(r, "y")};
  ZxValue values[] = {zx_number((int16_t)((uint32_t)pair >> 16) / 1000.0),
                      zx_number((int16_t)pair / 1000.0)};
  return zx_object(r, keys, values, 2);
}

static ZxValue window_accessibility_enabled(ZxRuntime *r, ZxValue self,
                                            const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_boolean(activity &&
                    (*jni)->CallBooleanMethod(jni, activity, accessibility_enabled));
}

static ZxValue picture_in_picture_available(ZxRuntime *r, ZxValue self,
                                            const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_boolean(activity &&
                    (*jni)->CallBooleanMethod(jni, activity, picture_available));
}

static void apply_picture_config(JNIEnv *env) {
  jstring label = picture_action.type == ZX_STRING
                      ? (*env)->NewString(env, picture_action.heap->text,
                                          (jsize)picture_action.heap->length)
                      : NULL;
  (*env)->CallVoidMethod(env, activity, picture_configure, (jboolean)picture_enabled,
                         label);
  if (label) {
    (*env)->DeleteLocalRef(env, label);
  }
}

static ZxValue picture_in_picture_configure(ZxRuntime *r, ZxValue self,
                                            const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  if ((n != 2 && n != 3) || args[0].type != ZX_BOOLEAN || args[1].type != ZX_FUNCTION ||
      (n == 3 && args[2].type != ZX_STRING)) {
    zx_error("window.pictureInPicture requires an enabled flag, a listener and an "
             "optional action label");
  }
  picture_callback = args[1];
  picture_action = n == 3 ? args[2] : zx_void();
  picture_enabled = args[0].number != 0;
  if (activity) {
    apply_picture_config(jni);
  }
  return zx_void();
}

static ZxValue picture_in_picture_enter(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                        size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_boolean(activity &&
                    (*jni)->CallBooleanMethod(jni, activity, picture_enter));
}

static ZxValue background_playback(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                   size_t n) {
  (void)r;
  (void)self;
  if (n != 3 || args[0].type != ZX_BOOLEAN || args[1].type != ZX_STRING ||
      args[2].type != ZX_FUNCTION) {
    zx_error("window.backgroundPlayback requires an enabled flag, status and listener");
  }
  playback_callback = args[2];
  if (!activity) {
    return zx_boolean(0);
  }
  ZxHeap *status = args[1].heap;
  jstring text = (*jni)->NewString(jni, status->text, (jsize)status->length);
  jboolean accepted = (*jni)->CallBooleanMethod(jni, activity, playback_configure,
                                                (jboolean)(args[0].number != 0), text);
  (*jni)->DeleteLocalRef(jni, text);
  return zx_boolean(accepted);
}

static ZxValue keep_screen_on(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)r;
  (void)self;
  if (n != 1 || args[0].type != ZX_BOOLEAN) {
    zx_error("window.keepScreenOn requires an enabled flag");
  }
  return zx_boolean(activity &&
                    (*jni)->CallBooleanMethod(jni, activity, screen_on,
                                              (jboolean)(args[0].number != 0)));
}

static void log_write(void *host, const char *bytes, size_t length) {
  (void)host;
  zx_log_bytes(1, bytes, length);
}

JNIEXPORT void JNICALL Java_com_ziran_app_CheckedRuntime_runtimeInitialize(
    JNIEnv *env, jclass host, jobject application, jobject assets, jstring directory,
    jobject window, jobject image) {
  STARTUP_BEGIN();
  runtime_owner = pthread_self();
  (void)host;
  (void)application;
  (void)window;
  jni = env;
  const char *root = (*env)->GetStringUTFChars(env, directory, NULL);
  if (!root || setenv("XDG_DATA_HOME", root, 1)) {
    zx_error("cannot set the Android data directory");
  }
  (*env)->ReleaseStringUTFChars(env, directory, root);
  AAssetManager *manager = AAssetManager_fromJava(env, assets);
  prepare_locale(manager);
#if defined(ZIRAN_ANDROID_RUNNER) && !defined(ZIRAN_ANDROID_APP_RUNNER)
  char error[512] = "Cannot map the ZX image";
  void *bytes = image ? (*env)->GetDirectBufferAddress(env, image) : NULL;
  jlong length = image ? (*env)->GetDirectBufferCapacity(env, image) : -1;
  if (!bytes || length < 0 || (uint64_t)length > SIZE_MAX ||
      !zx_protected_load(&machine, bytes, (size_t)length, error, sizeof error)) {
    zx_dispose(&machine);
    (*env)->ThrowNew(env, (*env)->FindClass(env, "java/lang/IllegalArgumentException"),
                     error);
    return;
  }
#else
  (void)image;
  load_packaged_image(&machine, manager);
#endif
  zx_host_prepare(&machine);
  machine.write = log_write;
  machine.locale_data = locale_data;
  zx_ui_timers_install(&machine);
  picture_callback = picture_action = zx_void();
  playback_callback = zx_void();
  picture_enabled = 0;
  picture_action_root = (ZxRoots){machine.roots, &picture_action, 1};
  picture_callback_root = (ZxRoots){&picture_action_root, &picture_callback, 1};
  playback_callback_root = (ZxRoots){&picture_callback_root, &playback_callback, 1};
  machine.roots = &playback_callback_root;
  zx_register_native(&machine, "window.tilt", window_tilt);
  zx_register_native(&machine, "html.document", html_missing);
  zx_register_native(&machine, "window.accessibilityEnabled",
                     window_accessibility_enabled);
  zx_register_native(&machine, "window.pictureInPictureAvailable",
                     picture_in_picture_available);
  zx_register_native(&machine, "window.pictureInPicture", picture_in_picture_configure);
  zx_register_native(&machine, "window.enterPictureInPicture",
                     picture_in_picture_enter);
  zx_register_native(&machine, "window.backgroundPlayback", background_playback);
  zx_register_native(&machine, "window.keepScreenOn", keep_screen_on);
#ifdef ZIRAN_PREPARE_SERVICES
  ZxAndroidContext services = {env, application, window};
  ZIRAN_PREPARE_SERVICES(&machine, &services);
#endif
  zx_data_prepare(&machine);
#if !defined(ZIRAN_ANDROID_RUNNER) || defined(ZIRAN_ANDROID_APP_RUNNER)
  STARTUP_MARK("host_prepare");
  /* The program may ask about the window while it starts. */
  zx_ui_prepare(&machine);
  zx_initialize(&machine);
  STARTUP_MARK("initialize");
#endif
}

#ifdef ZIRAN_ANDROID_RUNNER
// JNI boundaries own the error and the event loop. No sleeping on the UI thread.
static ZxValue run_step(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (n == 2) {
    zx_launch_call_json(r, args[0], args[1]);
  } else if (n == 1) {
    zx_start(r);
  }
  if (r->program.view < 0 && zx_async_pending(r)) {
    zx_async_step(r, ZX_FRAME_TASK_LIMIT);
  }
  if (r->program.view < 0 && !zx_async_pending(r)) {
    ZxValue result = zx_launch_result(r);
    if (n != 1) {
      return zx_launch_json(r, result);
    }
  }
  return zx_void();
}

static int runner_call(JNIEnv *env, const ZxValue *args, size_t count,
                       ZxValue *result) {
  ZxValue fn = zx_native_closure(&machine, run_step, NULL, 0);
  if (!zx_protected_call(&machine, fn, args, count, result)) {
    char *message = zx_to_utf8(&machine, zx_text(&machine, *result));
    (*env)->ThrowNew(env, (*env)->FindClass(env, "java/lang/IllegalArgumentException"),
                     message);
    free(message);
    return 0;
  }
  return 1;
}

// Collect the console tail once per VM turn. Many small writes should not
// cause one JNI transition and one Android text layout each.
typedef struct {
  char bytes[65536];
  size_t used;
} Console;

static void console_write(void *host, const char *bytes, size_t length) {
  Console *output = host;
  size_t capacity = sizeof output->bytes;
  if (length >= capacity) {
    bytes += length - capacity;
    length = capacity;
    output->used = 0;
  } else if (length > capacity - output->used) {
    size_t keep = (capacity - length) / 2;
    memmove(output->bytes, output->bytes + output->used - keep, keep);
    output->used = keep;
  }
  memcpy(output->bytes + output->used, bytes, length);
  output->used += length;
}

JNIEXPORT jobjectArray JNICALL
Java_com_ziran_app_RunnerActivity_runtimeExports(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  if (machine.program.view >= 0) {
    return NULL;
  }
  const ZxModule *root = &machine.program.modules[machine.program.root];
  size_t count = zx_image_is_library(&machine) ? root->export_count : 0;
  jobjectArray result = (*env)->NewObjectArray(
      env, (jsize)count, (*env)->FindClass(env, "java/lang/String"), NULL);
  for (size_t i = 0; i < count; i++) {
    ZxHeap *name = machine.program.strings[root->exports[i].name].heap;
    jstring text = (*env)->NewString(env, name->text, (jsize)name->length);
    (*env)->SetObjectArrayElement(env, result, (jsize)i, text);
    (*env)->DeleteLocalRef(env, text);
  }
  return result;
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_RunnerActivity_runtimeStep(
    JNIEnv *env, jobject self, jstring name, jstring arguments) {
  assert_runtime_owner();
  jni = env;
  static Console output;
  output.used = 0;
  machine.write = console_write;
  machine.host = &output;
  ZxValue inputs[] = {name ? from_java(name) : zx_void(),
                      arguments ? from_java(arguments) : zx_void()};
  ZxValue result;
  size_t n = name ? 2 : arguments ? 1 : 0;
  int ok = runner_call(env, inputs, n, &result);
  if (ok && result.type == ZX_STRING) {
    size_t length;
    char *bytes = zx_to_utf8_bytes(&machine, result, &length);
    console_write(&output, bytes, length);
    console_write(&output, "\n", 1);
    free(bytes);
  }
  machine.write = log_write;
  machine.host = NULL;
  if (ok && output.used) {
    jmethodID append = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, self),
                                           "appendOutput", "([B)V");
    jbyteArray bytes = (*env)->NewByteArray(env, (jsize)output.used);
    if (bytes) {
      (*env)->SetByteArrayRegion(env, bytes, 0, (jsize)output.used,
                                 (const jbyte *)output.bytes);
      (*env)->CallVoidMethod(env, self, append, bytes);
    }
  }
  return ok && zx_async_pending(&machine);
}
#endif

JNIEXPORT void JNICALL Java_com_ziran_app_CheckedRuntime_runtimeDispose(JNIEnv *env,
                                                                        jclass host) {
  assert_runtime_owner();
  (void)host;
  jni = env;
  zx_dispose(&machine);
  if (wake_queue >= 0) {
    ALooper_removeFd(ALooper_forThread(), wake_queue);
    close(wake_queue);
    wake_queue = -1;
    wake_pending = 0;
  }
  memset(&machine, 0, sizeof machine);
  started_view = 0;
}

/* ALooper is level triggered. A module may not drain its descriptor until a
   later frame (or until the window returns). Consume only readiness edges here,
   leaving the data for the module, so a paused activity cannot spin the UI thread. */
static int wake_ready(int descriptor, int events, void *data) {
  (void)events;
  (void)data;
  struct epoll_event ready[16];
  if (epoll_wait(descriptor, ready, 16, 0) > 0 && !wake_pending) {
    wake_pending = 1;
    if (jni && activity) {
      (*jni)->CallVoidMethod(jni, activity, schedule_wake);
    }
  }
  return 1;
}

int platform_wake(int descriptor, int on) {
  ALooper *looper = ALooper_forThread();
  if (!looper || descriptor < 0) {
    return -1;
  }
  if (!on) {
    if (wake_queue >= 0) {
      epoll_ctl(wake_queue, EPOLL_CTL_DEL, descriptor, NULL);
    }
    return 0;
  }
  if (wake_queue < 0) {
    wake_queue = epoll_create1(EPOLL_CLOEXEC);
    if (wake_queue < 0) {
      return -1;
    }
    if (ALooper_addFd(looper, wake_queue, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT,
                      wake_ready, NULL) != 1) {
      close(wake_queue);
      wake_queue = -1;
      return -1;
    }
  }
  struct epoll_event edge = {.events = EPOLLIN | EPOLLET};
  return epoll_ctl(wake_queue, EPOLL_CTL_ADD, descriptor, &edge);
}

/* A press and its release can both be queued before the runtime wakes.
 * Starting the press must leave the release visible to speculative work. */
static atomic_int touch_waiting;

static int input_waiting(void) {
  return atomic_load_explicit(&touch_waiting, memory_order_relaxed);
}

static void capture_prepared(const App *page);
static void prepare_labels(void);
static void open_pictures(JNIEnv *env);

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeStart(JNIEnv *env,
                                                                  jobject self) {
  assert_runtime_owner();
  jni = env;
  activity = (*env)->NewGlobalRef(env, self);
  activity_class = (*env)->NewGlobalRef(env, (*env)->GetObjectClass(env, self));
  measure =
      (*env)->GetMethodID(env, activity_class, "measure", "(Ljava/lang/String;FIIF)I");
  font_metrics = (*env)->GetMethodID(env, activity_class, "fontMetrics", "(FII)[I");
  find_word =
      (*env)->GetMethodID(env, activity_class, "word", "(Ljava/lang/String;I)[I");
  text_input_dictionary = dictionary_word;
  sample_tilt = (*env)->GetMethodID(env, activity_class, "sampleTilt", "()I");
  invalidate = (*env)->GetMethodID(env, activity_class, "requestFrame", "()V");
  schedule_wake =
      (*env)->GetMethodID(env, activity_class, "scheduleServiceFrame", "()V");
  accessibility_enabled =
      (*env)->GetMethodID(env, activity_class, "accessibilityEnabled", "()Z");
  picture_available =
      (*env)->GetMethodID(env, activity_class, "pictureInPictureAvailable", "()Z");
  picture_configure = (*env)->GetMethodID(
      env, activity_class, "configurePictureInPicture", "(ZLjava/lang/String;)V");
  picture_enter = (*env)->GetMethodID(env, activity_class, "enterPictureWindow", "()Z");
  playback_configure = (*env)->GetMethodID(
      env, activity_class, "configureBackgroundPlayback", "(ZLjava/lang/String;)Z");
  screen_on = (*env)->GetMethodID(env, activity_class, "keepScreenOn", "(Z)Z");
  label = (*env)->GetMethodID(env, activity_class, "drawLabel",
                              "(Landroid/graphics/Canvas;Ljava/lang/String;IIFIIIF)V");
  clipped_label = (*env)->GetMethodID(
      env, activity_class, "drawClippedLabel",
      "(Landroid/graphics/Canvas;Ljava/lang/String;IIFIIIIIIIFII)V");
  wake_decoder = (*env)->GetMethodID(env, activity_class, "wakeDecoder", "()V");
  decode_picture = (*env)->GetMethodID(env, activity_class, "decodePicture", "(I[BZ)V");
  draw_counter = (*env)->GetMethodID(env, activity_class, "drawCounter",
                                     "(Landroid/graphics/Canvas;IIIIIFI)V");
  draw_svg = (*env)->GetMethodID(env, activity_class, "drawSvg",
                                 "(Landroid/graphics/Canvas;[F[IIIII)V");
  input_modifiers = 0;
  open_pictures(env);
  if (!started_view) {
#ifdef ZIRAN_ANDROID_RUNNER
    ZxValue result, start = zx_void();
    if (!runner_call(env, &start, 1, &result)) {
      return;
    }
#else
    zx_start(&machine);
#endif
    started_view = 1;
  }
  zx_ui_request_page_preloads(&page_preloads);
  zx_ui_prepared = capture_prepared;
  zx_ui_idle = prepare_labels;
  zx_ui_input_waiting = input_waiting;
  zx_ui_open(&machine);
  if (picture_enabled) {
    apply_picture_config(env);
  }
}

static void text_masks_clear(void);

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeStop(JNIEnv *env,
                                                                 jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  android_gpu_stop();
  clear_access_actions();
  text_masks_clear();
  if (android_scene3d_capture_reset) {
    android_scene3d_capture_reset();
  }
  if (scene) {
    zx_ui_close();
  }
  for (size_t i = 0; i < TEXT_SLOTS; i++) {
    if (labels[i].string) {
      (*env)->DeleteGlobalRef(env, labels[i].string);
    }
  }
  android_svg_close(env);
  memset(labels, 0, sizeof labels);
  label_clock = 0;
  memset(heights, 0, sizeof heights);
  gpu_pictures_close();
  refresh_page_preloads = 0;
  (*env)->DeleteGlobalRef(env, activity);
  (*env)->DeleteGlobalRef(env, activity_class);
  activity = activity_class = NULL;
}

JNIEXPORT jstring JNICALL Java_com_ziran_app_CheckedRuntime_runtimeInstalledService(
    JNIEnv *env, jclass host, jstring id, jstring request, jboolean update_view) {
  assert_runtime_owner();
  (void)host;
  jni = env;
  if (!id || !request) {
    return NULL;
  }
  const char *name = (*env)->GetStringUTFChars(env, id, NULL);
  if (!name) {
    return NULL;
  }
  const jchar *text = (*env)->GetStringChars(env, request, NULL);
  if (!text) {
    (*env)->ReleaseStringUTFChars(env, id, name);
    return NULL;
  }
  ZxValue input =
      zx_string(&machine, text, (size_t)(*env)->GetStringLength(env, request));
  (*env)->ReleaseStringChars(env, request, text);
  ZxValue answer = zx_app_export_service(&machine, name, input);
  (*env)->ReleaseStringUTFChars(env, id, name);
  if (answer.type != ZX_STRING) {
    return NULL;
  }
  jstring reply = (*env)->NewString(env, answer.heap->text, (jsize)answer.heap->length);
  if (scene && update_view) {
    zx_ui_update();
  }
  return reply;
}

JNIEXPORT jint JNICALL Java_com_ziran_app_CheckedRuntime_runtimeServiceFrame(
    JNIEnv *env, jclass host, jstring id, jint interval) {
  assert_runtime_owner();
  (void)host;
  jni = env;
  if (!id) {
    return -1;
  }
  /* No Activity frame drives the async queue after a cold broadcast. Run
   * one bounded batch before the service checks for completed jobs. */
  if (zx_async_ready(&machine)) {
    zx_async_step(&machine, ZX_FRAME_TASK_LIMIT);
  }
  const char *name = (*env)->GetStringUTFChars(env, id, NULL);
  if (!name) {
    return -1;
  }
  int pending = zx_app_service_frame(&machine, name);
  (*env)->ReleaseStringUTFChars(env, id, name);
  if (scene) {
    zx_ui_update();
  }
  return pending ? (jint)ceil(zx_async_delay_ms(&machine, interval)) : -1;
}

static char window_state[16];

/* No frame runs what waits in the background, so the pause gives it this long. */
enum { PAUSE_TASKS_MS = 500 };

static ZxValue tell_window_state(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                 size_t n) {
  (void)self;
  (void)args;
  (void)n;
  r->window_state(r, window_state);
  double end = zx_frame_clock() + PAUSE_TASKS_MS;
  while (zx_async_ready(r) && zx_frame_clock() < end) {
    zx_async_step(r, ZX_FRAME_TASK_LIMIT);
  }
  return zx_void();
}

/* The program hears of the pause before the services finish their writes, so it can
 * still save. Its error waits until they have finished. */
JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeWindowState(JNIEnv *env,
                                                                        jobject self,
                                                                        jstring state) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  ZxValue result = zx_void();
  ZxRoots root = {machine.roots, &result, 1};
  machine.roots = &root;
  int told = 1;
  if (machine.window_state) {
    memset(window_state, 0, sizeof window_state);
    (*env)->GetStringUTFRegion(env, state, 0, (*env)->GetStringLength(env, state),
                               window_state);
    ZxValue tell = zx_native_closure(&machine, tell_window_state, NULL, 0);
    told = zx_protected_call(&machine, tell, NULL, 0, &result);
  }
  if (machine.flush_services) {
    machine.flush_services(&machine);
  }
  machine.roots = root.parent;
  if (!told) {
    zx_throw(&machine, result);
  }
  if (scene) {
    zx_ui_update();
  }
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimePictureEvent(
    JNIEnv *env, jobject self, jstring event) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  if (picture_callback.type != ZX_FUNCTION) {
    return;
  }
  ZxValue argument = from_java(event);
  zx_call(&machine, picture_callback, &argument, 1);
  if (machine.flush_services) {
    machine.flush_services(&machine);
  }
  if (scene) {
    zx_ui_update();
  }
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimePlaybackVisibility(
    JNIEnv *env, jobject self, jboolean visible, jdouble time) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  if (playback_callback.type == ZX_FUNCTION) {
    ZxValue arguments[] = {zx_boolean(visible), zx_number(time)};
    zx_call(&machine, playback_callback, arguments, 2);
  }
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeContacts(
    JNIEnv *env, jobject self, jint action, jint changed, jint count,
    jfloatArray points, jint modifiers) {
  assert_runtime_owner();
  (void)self;
  if (count < 1 || count > 32 || changed < 0 || changed >= count ||
      (*env)->GetArrayLength(env, points) < count * 3) {
    return;
  }
  jfloat contacts[32 * 3];
  (*env)->GetFloatArrayRegion(env, points, 0, count * 3, contacts);
  if ((*env)->ExceptionCheck(env)) {
    return;
  }
  jni = env;
  input_modifiers = (unsigned)modifiers;
  zx_ui_pointer_contacts(contacts, count, changed,
                         action == 5                  ? 0
                         : action == 6 || action == 1 ? 2
                         : action == 3                ? 3
                                                      : 1);
}

/* A press returns 1 when an element takes the finger, and 2 when it only hears of it.
 * Kind 5 tells such an element of a move. */
JNIEXPORT jint JNICALL Java_com_ziran_app_ZxActivity_runtimePointer(
    JNIEnv *env, jobject self, jint kind, jint x, jint y, jint modifiers, jint tool) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  input_modifiers = (unsigned)modifiers;
  if (kind == 0) {
    int taken = tool == 1 ? zx_ui_touch_down_on_frame(x, y)
                          : zx_ui_pointer_down(x, y,
                                               (tool == 2 || tool == 4) ? "pen"
                                               : tool == 3              ? "mouse"
                                                                        : "");
    return taken ? 1 : zx_ui_touched() ? 2 : 0;
  }
  if (kind == 1) {
    zx_ui_pointer_move(x, y);
  } else if (kind == 2 || kind == 3) {
    zx_ui_pointer_up(x, y, kind == 3);
  } else if (kind == 4) {
    zx_ui_pointer_leave();
  } else if (kind == 5) {
    zx_ui_touch(TOUCH_MOVE, x, y);
  }
  return 0;
}

/* Callable by the UI thread, before it hands the touch over. PRESS is the time of a
 * finger that comes down, or 0. */
JNIEXPORT jboolean JNICALL
Java_com_ziran_app_ZxActivity_runtimeTouchWaiting(JNIEnv *env, jobject self) {
  (void)env;
  (void)self;
  return input_waiting() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_nativeTouchWaiting(JNIEnv *env,
                                                                        jobject self,
                                                                        jdouble press) {
  (void)env;
  (void)self;
  atomic_fetch_add_explicit(&touch_waiting, 1, memory_order_relaxed);
  if (press > 0) {
    android_gpu_hold_glide(press);
  }
}

/* Callable by the UI thread: the window moves contents that the program gave to this
 * finger while the program is busy. SPEED is that of the contents. */
JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_nativeFinger(
    JNIEnv *env, jobject self, jint gesture, jboolean released, jfloat x, jfloat y,
    jdouble time, jfloat speed_x, jfloat speed_y, jint slowest) {
  (void)env;
  (void)self;
  android_gpu_finger(&(GpuFinger){.gesture = gesture,
                                  .released = released,
                                  .x = x,
                                  .y = y,
                                  .time = time,
                                  .speed_x = speed_x,
                                  .speed_y = speed_y,
                                  .slowest = slowest});
}

/* The next press belongs to what was visible at TIME, in frame milliseconds. */
JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimePressTime(JNIEnv *env,
                                                                      jobject self,
                                                                      jdouble time) {
  assert_runtime_owner();
  (void)env;
  (void)self;
  atomic_fetch_sub_explicit(&touch_waiting, 1, memory_order_relaxed);
  android_gpu_touch_done();
  zx_ui_press_time(time);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeFrameInterval(
    JNIEnv *env, jobject self, jdouble milliseconds) {
  assert_runtime_owner();
  (void)env;
  (void)self;
  zx_ui_frame_interval(milliseconds);
  android_gpu_interval(milliseconds);
}

JNIEXPORT jint JNICALL Java_com_ziran_app_ZxActivity_runtimeFrame(JNIEnv *env,
                                                                  jobject self,
                                                                  jdouble time) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  wake_pending = 0;
  dispatching_frame = 1;
#if ZIRAN_ANDROID_FRAME_TIMING
  double frame_start = zx_frame_clock();
#endif
  int changed = zx_ui_frame(time);
#if ZIRAN_ANDROID_FRAME_TIMING
  zx_ui_frame_span("frame", frame_start);
#endif
  dispatching_frame = 0;
  if (android_scene3d_ready && android_scene3d_ready() && !changed) {
    changed = ZX_UI_PIXELS;
  }
  return changed;
}

static int next_frame(int delay) {
  if (wake_pending) {
    return 0;
  }
  int decoding = android_scene3d_decoding && android_scene3d_decoding();
  return decoding && (delay < 0 || delay > 16) ? 16 : delay;
}

JNIEXPORT jint JNICALL Java_com_ziran_app_ZxActivity_runtimeFrameDelay(JNIEnv *env,
                                                                       jobject self,
                                                                       jint unchanged) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  return next_frame(zx_ui_frame_delay(unchanged));
}

JNIEXPORT jint JNICALL
Java_com_ziran_app_ZxActivity_runtimeFrameDeadline(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  return next_frame(zx_ui_frame_deadline_delay());
}

#if ZIRAN_ANDROID_INPUT_TIMING
JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeInputTimingBegin(
    JNIEnv *env, jobject self, jlong id, jlong event_ms, jlong received_ms,
    jlong before, jlong after) {
  assert_runtime_owner();
  (void)env;
  (void)self;
  android_input_begin(&input_timing, (uint64_t)id, (uint64_t)event_ms,
                      (uint64_t)received_ms, (uint64_t)before, (uint64_t)after);
}

JNIEXPORT void JNICALL
Java_com_ziran_app_ZxActivity_runtimeInputTimingEnd(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)env;
  (void)self;
  android_input_end(&input_timing);
}
#endif

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeTap(JNIEnv *env,
                                                                jobject self, jint x,
                                                                jint y,
                                                                jint modifiers) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  input_modifiers = (unsigned)modifiers;
  zx_ui_pointer_tap(x, y);
  input_modifiers = 0;
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeContextMenu(
    JNIEnv *env, jobject self, jint x, jint y, jint modifiers) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  input_modifiers = (unsigned)modifiers;
  zx_ui_context_menu(x, y);
  input_modifiers = 0;
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimeKey(
    JNIEnv *env, jobject self, jint key, jstring text, jint modifiers,
    jboolean editing) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  input_modifiers = (unsigned)modifiers;
  char *typed = zx_to_utf8(&machine, from_java(text));
  int handled = 1;
  if (editing) {
    handled = zx_ui_key_event((unsigned long)key, typed);
    if (!handled && key == 0xff0d) {
      handled = zx_ui_form_enter();
    }
  } else {
    zx_ui_key((unsigned long)key, typed);
  }
  free(typed);
  input_modifiers = 0;
  return handled ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeFinishKey(JNIEnv *env,
                                                                      jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_update();
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimeText(
    JNIEnv *env, jobject self, jstring value, jint anchor, jint caret) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_text_selection(from_java(value), (int)anchor, (int)caret);
  return zx_ui_pending_text() != NULL ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeSelection(JNIEnv *env,
                                                                      jobject self,
                                                                      jint anchor,
                                                                      jint caret) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_selection((int)anchor, (int)caret);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeEditorScroll(JNIEnv *env,
                                                                         jobject self,
                                                                         jint pixels) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_scroll_input(pixels);
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimePointerYield(
    JNIEnv *env, jobject self, jint x, jint y, jint dx, jint dy) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  return zx_ui_pointer_yield(x, y, dx, dy) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimePan(JNIEnv *env,
                                                                jobject self, jint dx,
                                                                jint dy, jint gesture,
                                                                jfloat x, jfloat y) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_pan_finger(gesture, x, y);
  zx_ui_pan(dx, dy);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimePanEnd(
    JNIEnv *env, jobject self, jfloat x, jfloat y, jint slowest, jfloat density) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_pan_end(x, y, slowest, density);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeMotionScale(JNIEnv *env,
                                                                        jobject self,
                                                                        jfloat scale,
                                                                        jboolean dark) {
  assert_runtime_owner();
  (void)env;
  (void)self;
  zx_ui_motion_scale(scale);
  zx_ui_scrollbars(1, dark);
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimePanTouch(
    JNIEnv *env, jobject self, jint x, jint y, jint gesture, jfloat touch_x,
    jfloat touch_y) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  /* Catching a glide redraws the list immediately, before the first move.
   * Let that scene follow the new finger even while the runtime is busy. */
  zx_ui_pan_finger(gesture, touch_x, touch_y);
  if (zx_ui_pan_touch(x, y)) {
    return JNI_TRUE;
  }
  zx_ui_pan_finger(0, 0, 0);
  return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimeTouchMenu(JNIEnv *env,
                                                                          jobject self,
                                                                          jint x,
                                                                          jint y) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  return zx_ui_touch_menu(x, y) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimeTextHold(JNIEnv *env,
                                                                         jobject self,
                                                                         jint x,
                                                                         jint y) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  return zx_ui_text_hold(x, y) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeTextPull(JNIEnv *env,
                                                                     jobject self,
                                                                     jint x, jint y) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_text_pull(x, y);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeTextGrip(
    JNIEnv *env, jobject self, jboolean last, jint x, jint y, jboolean taken) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_text_grip(last == JNI_TRUE, x, y, taken == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeTextAll(JNIEnv *env,
                                                                    jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_text_select_all();
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeTextClear(JNIEnv *env,
                                                                      jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_text_clear();
}

JNIEXPORT jstring JNICALL
Java_com_ziran_app_ZxActivity_runtimeTextSelected(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  char *text = zx_ui_text_selected();
  jstring result = text ? java_text(text) : NULL;
  free(text);
  return result;
}

JNIEXPORT jintArray JNICALL
Java_com_ziran_app_ZxActivity_runtimeTextEnds(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)self;
  int places[8];
  jint values[8];
  if (!zx_ui_text_ends(places)) {
    return NULL;
  }
  for (int i = 0; i < 8; i++) {
    values[i] = places[i];
  }
  jintArray result = (*env)->NewIntArray(env, 8);
  if (result) {
    (*env)->SetIntArrayRegion(env, result, 0, 8, values);
  }
  return result;
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeViewport(
    JNIEnv *env, jobject self, jint width, jint height, jfloat density) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  /* The raster scale includes viewport rounding. Fingers and flings use the
   * display density, even when the logical width is a fractional point. */
  zx_ui_pan_density(density);
  zx_ui_resize(width, height);
}

/* EditText is a separate Android view above the GPU surface. Send the same
 * top-layer geometry that was just drawn, including its window transform. */
static jstring editor_overlay(const Bundle *b, int index) {
  if (!b || index < 0 || index >= b->nnode) {
    return java_text("");
  }
  char geometry[320];
  native_view_shape(b, index, geometry, sizeof geometry);
  return java_text(geometry);
}

/* Three strings per element with a native view, in scene order: what it shows, its
 * place and what covers it. NULL without any. See native_views.h. */
JNIEXPORT jobjectArray JNICALL
Java_com_ziran_app_ZxActivity_runtimeNativeViews(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  const Bundle *b = bundle_active();
  int count = 0;
  for (int at = -1; b && (at = native_view_next(b, at)) >= 0;) {
    count++;
  }
  if (!count) {
    return NULL;
  }
  jobjectArray result = (*env)->NewObjectArray(
      env, count * 3, (*env)->FindClass(env, "java/lang/String"), NULL);
  int out = 0;
  for (int at = -1; (at = native_view_next(b, at)) >= 0;) {
    char place[400];
    native_view_place(b, at, place, sizeof place);
    char *cover = native_view_cover(b, at);
    const char *strings[] = {native_view_name(b, at), place, cover};
    for (int i = 0; i < 3; i++) {
      jstring text = java_text(strings[i]);
      (*env)->SetObjectArrayElement(env, result, out++, text);
      (*env)->DeleteLocalRef(env, text);
    }
    free(cover);
  }
  return result;
}

/* Flat snapshot: submission serial, focused semantic ID, then nine strings per
 * field (ID, value, autocomplete, type, hint, x, y, width, height). Scene node
 * indices are deliberately not identities: reactive renders renumber them. */
JNIEXPORT jobjectArray JNICALL
Java_com_ziran_app_ZxActivity_runtimeAutofill(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  Bundle *b = bundle_active();
  int count = 0;
  for (int i = 0; b && scene && i < scene->nbutton; i++) {
    const AppButton *button = &scene->button[i];
    if (button->kind == 3 && zx_ui_autofill_field(button->arg)) {
      count++;
    }
  }
  jobjectArray result = (*env)->NewObjectArray(
      env, 2 + count * 9, (*env)->FindClass(env, "java/lang/String"), NULL);
  char serial[32];
  snprintf(serial, sizeof serial, "%u", zx_ui_form_submission());
  (*env)->SetObjectArrayElement(env, result, 0, java_text(serial));
  (*env)->SetObjectArrayElement(env, result, 1, java_text(zx_ui_focused_input()));
  int out = 2;
  for (int i = 0; b && scene && i < scene->nbutton; i++) {
    const AppButton *button = &scene->button[i];
    if (button->kind != 3 || !zx_ui_autofill_field(button->arg)) {
      continue;
    }
    const Node *node = &b->node[button->arg];
    const char *id = select_string(node, SEM_ID);
    const char *value = select_string(node, SEM_VALUE);
    const char *pending = zx_ui_pending_text();
    if (pending && !strcmp(id, zx_ui_focused_input())) {
      value = pending;
    }
    const char *strings[] = {id, value, select_string(node, SEM_AUTOCOMPLETE),
                             select_string(node, SEM_TYPE),
                             select_string(node, SEM_PLACEHOLDER)};
    for (int j = 0; j < 5; j++) {
      jstring text = java_text(strings[j]);
      (*env)->SetObjectArrayElement(env, result, out++, text);
      (*env)->DeleteLocalRef(env, text);
    }
    int bounds[] = {button->x, button->y, button->w, button->h};
    for (int j = 0; j < 4; j++) {
      char number[32];
      snprintf(number, sizeof number, "%d", bounds[j]);
      jstring text = java_text(number);
      (*env)->SetObjectArrayElement(env, result, out++, text);
      (*env)->DeleteLocalRef(env, text);
    }
  }
  return result;
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimeAutofillValue(
    JNIEnv *env, jobject self, jstring id, jstring value) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  char *identity = zx_to_utf8(&machine, from_java(id));
  int applied = zx_ui_autofill(identity, from_java(value));
  free(identity);
  return applied ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobjectArray JNICALL
Java_com_ziran_app_ZxActivity_runtimeInput(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  const char *focused = zx_ui_focused_input();
  if (!*focused) {
    return NULL;
  }
  Bundle *b = bundle_active();
  if (!b) {
    return NULL;
  }
  for (int i = 0; i < scene->nbutton; i++) {
    const AppButton *button = &scene->button[i];
    if (button->kind != 3 || button->arg < 0 || button->arg >= b->nnode) {
      continue;
    }
    Node *node = &b->node[button->arg];
    const char *id = "", *value = "", *type = "text", *hint = "";
    for (int j = 0; j < node->nsem; j++) {
      SemAttr *a = &node->sem[j];
      if (a->type != SEM_STRING) {
        continue;
      }
      if (a->key == SEM_ID) {
        id = a->str;
      }
      if (a->key == SEM_VALUE) {
        value = a->str;
      }
      if (a->key == SEM_TYPE) {
        type = a->str;
      }
      if (a->key == SEM_PLACEHOLDER) {
        hint = a->str;
      }
    }
    if (strcmp(id, focused)) {
      continue;
    }

    enum { EDITOR_FIELDS = 45 };

    size_t overlays = zx_ui_input_overlay_count();
    jobjectArray result =
        (*env)->NewObjectArray(env, EDITOR_FIELDS + (jsize)overlays,
                               (*env)->FindClass(env, "java/lang/String"), NULL);
    const char *pending = zx_ui_pending_text();
    const char *strings[] = {id, pending ? pending : value, type, hint};
    AppClip input_box = {button->x, button->y, button->w, button->h};
    AppClip visible = scene->editor.clipped
                          ? app_clip_intersect(input_box, scene->editor.clip)
                          : input_box;
    int input_clip[] = {visible.x - button->x, visible.y - button->y, visible.w,
                        visible.h};
    int caret_token = 0, caret_value = -1;
    zx_ui_input_caret_request(&caret_token, &caret_value);
    int selection_token, selection_anchor, selection_caret;
    zx_ui_input_selection_request(&selection_token, &selection_anchor,
                                  &selection_caret);
    size_t run_capacity = scene->editor.run_count * 120 + 1;
    char *rich = calloc(run_capacity, 1);
    if (!rich) {
      zx_error("out of memory");
    }
    // Styled children partition the value in byte order. Convert just each
    // new slice so a long formatted entry takes one pass across its text.
    size_t run_length = 0, previous = 0, units = 0;
    for (size_t k = 0; k < scene->editor.run_count; k++) {
      const TextRun *run = &scene->editor.runs[k];
      units += text_input_utf16(value + previous, run->end - previous);
      previous = run->end;
      run_length += (size_t)snprintf(rich + run_length, run_capacity - run_length,
                                     "%zu,%g,%d,%d,%d,%u;", units, run->font.size,
                                     run->font.weight, run->font.italic,
                                     (int)run->color, run->decoration);
    }
    /* The native editor is positioned at the field corner in its own view. */
    char transform[128] = "";
    if (scene->editor.transformed) {
      float m[6];
      memcpy(m, scene->editor.transform, sizeof m);
      app_transform_shift(m, -button->x, -button->y);
      snprintf(transform, sizeof transform, "%.9g,%.9g,%.9g,%.9g,%.9g,%.9g", m[0], m[2],
               m[4], m[1], m[3], m[5]);
    }
    for (int j = 0; j < EDITOR_FIELDS; j++) {
      char number[32];
      const char *value = j < 4 ? strings[j] : number;
      if (j >= 4 && j < 8) {
        snprintf(number, sizeof number, "%d",
                 j == 4   ? button->x
                 : j == 5 ? button->y
                 : j == 6 ? button->w
                          : button->h);
      }
      if (j == 15 || j == 16) {
        snprintf(number, sizeof number, "%d",
                 (int)(j == 15 ? scene->editor.color : scene->editor.bg));
      }
      if (j == 17) {
        snprintf(number, sizeof number, "%g", button->size);
      }
      if (j >= 18 && j < 22) {
        const int padding[] = {scene->editor.padding_top, scene->editor.padding_right,
                               scene->editor.padding_bottom,
                               scene->editor.padding_left};
        snprintf(number, sizeof number, "%d", padding[j - 18]);
      }
      if (j == 22) {
        snprintf(number, sizeof number, "%d", scene->editor.weight);
      }
      if (j == 23) {
        snprintf(number, sizeof number, "%d", scene->editor.italic);
      }
      if (j == 24) {
        snprintf(number, sizeof number, "%g", scene->editor.letter_spacing);
      }
      if (j == 25) {
        snprintf(number, sizeof number, "%d", scene->editor.line_height);
      }
      if (j == 30) {
        snprintf(number, sizeof number, "%d", (int)scene->editor.selection_bg);
      }
      if (j == 31) {
        snprintf(number, sizeof number, "%d", (int)scene->editor.selection_color);
      }
      if (j == 32) {
        const unsigned style = scene->editor.selection_style;
        snprintf(number, sizeof number, "%u", (style & 2) | (style & 5 ? 1 : 0));
      }
      if (j >= 26 && j < 30) {
        snprintf(number, sizeof number, "%d", input_clip[j - 26]);
      }
      if (j >= 33 && j < 35) {
        snprintf(number, sizeof number, "%d", j == 33 ? caret_token : caret_value);
      }
      if (j >= 35 && j < 38) {
        snprintf(number, sizeof number, "%d",
                 j == 35   ? selection_token
                 : j == 36 ? selection_anchor
                           : selection_caret);
      }
      if (j == 38) {
        snprintf(number, sizeof number, "%d %d", scene->editor.align,
                 scene->editor.direction);
      }
      if (j >= 8 && j < 15) {
        static const int keys[] = {SEM_READONLY,  SEM_DISABLED,     SEM_MAXLENGTH, -1,
                                   SEM_INPUTMODE, SEM_AUTOCOMPLETE, SEM_REQUIRED};
        value = j == 10 ? "-1" : "";
        if (j == 11) {
          value = !strcmp(zx_ui_input_tag(), "textarea") ? "1" : "0";
        }
        for (int k = 0; k < node->nsem; k++) {
          if (node->sem[k].key == keys[j - 8]) {
            if (node->sem[k].type == SEM_STRING) {
              value = node->sem[k].str;
            } else {
              snprintf(number, sizeof number, "%d", node->sem[k].int_value);
              value = number;
            }
          }
        }
      }
      if (j == 39) {
        value = rich;
      } else if (j == 40) {
        value = transform;
      } else if (j > 40) {
        static const int hints[] = {SEM_AUTOCAPITALIZE, SEM_AUTOCORRECT,
                                    SEM_ENTERKEYHINT, SEM_EDITOR_OPTIONS};
        value = select_string(node, hints[j - 41]);
      }
      jstring s = java_text(value);
      (*env)->SetObjectArrayElement(env, result, j, s);
      (*env)->DeleteLocalRef(env, s);
    }
    free(rich);
    for (size_t j = 0; j < overlays; j++) {
      jstring geometry = editor_overlay(b, zx_ui_input_overlay(j));
      (*env)->SetObjectArrayElement(env, result, EDITOR_FIELDS + (jsize)j, geometry);
      (*env)->DeleteLocalRef(env, geometry);
    }
    return result;
  }
  return NULL;
}

static jbyteArray java_bytes(JNIEnv *env, const unsigned char *bytes, size_t length) {
  jbyteArray copy = length <= INT_MAX ? (*env)->NewByteArray(env, (jsize)length) : NULL;
  if (copy) {
    (*env)->SetByteArrayRegion(env, copy, 0, (jsize)length, (const jbyte *)bytes);
  }
  (*env)->ExceptionClear(env);
  return copy;
}

/* The bytes of a picture for Java, or the path of its file. */
static jbyteArray java_picture(JNIEnv *env, const unsigned char *bytes, size_t length,
                               const char *mime, jint *file) {
  *file = mime && !strcmp(mime, ZX_PICTURE_FILE);
  const char *path = *file ? ((const ZxPictureFile *)bytes)->path : NULL;
  return path ? java_bytes(env, (const unsigned char *)path, strlen(path))
              : java_bytes(env, bytes, length);
}

static int picture_tiny(int job, const AppImage *source) {
  unsigned char rgba[TINY_PNG_PIXELS * 4];
  int w, h;
  if ((source->mime && !strcmp(source->mime, ZX_PICTURE_FILE)) ||
      !tiny_png(source->bytes, source->length, rgba, &w, &h) ||
      !gpu_picture_wanted(job)) {
    return 0;
  }
  const int shown = gpu_picture_reduce(job, w, h);
  gpu_picture_done(job, shown ? &(GpuPixels){rgba, w, h, w * 4, 0} : NULL);
  return 1;
}

#ifdef ZIRAN_ANDROID_AVIF
/* BitmapFactory cannot read packaged AVIF pictures on older Android versions. */
static int picture_avif(const unsigned char *bytes, size_t length, const char *mime) {
  return (!mime || strcmp(mime, ZX_PICTURE_FILE)) &&
         avifPeekCompatibleFileType(&(avifROData){bytes, length});
}

static void decode_avif(int job, const unsigned char *bytes, size_t length) {
  int w, h;
  unsigned char *rgba = avif_decode_rgba(bytes, length, &w, &h);
  int step = rgba ? gpu_picture_reduce(job, w, h) : 0;
  if (!step) {
    free(rgba);
    gpu_picture_done(job, NULL);
    return;
  }
  /* Compact into the same buffer and premultiply for the renderer. */
  unsigned char *out = rgba;
  for (int y = 0; y < h; y += step) {
    if (step == 1) {
      gpu_premultiply(out, out, w);
      out += (size_t)w * 4;
      continue;
    }
    for (int x = 0; x < w; x += step) {
      const unsigned char *p = rgba + (y * w + x) * 4;
      unsigned alpha = p[3];
      for (int c = 0; c < 3; c++) {
        *out++ = (unsigned char)((p[c] * alpha + 127) / 255);
      }
      *out++ = (unsigned char)alpha;
    }
  }
  gpu_picture_take(job, rgba, (w + step - 1) / step, (h + step - 1) / step);
}
#endif

static int picture_decode(int job, const AppImage *source, int now) {
  (void)now;
#ifdef ZIRAN_ANDROID_AVIF
  if (picture_avif(source->bytes, source->length, source->mime)) {
    if (!gpu_picture_wanted(job)) {
      return 0;
    }
    decode_avif(job, source->bytes, source->length);
    return 1;
  }
#endif
  if (picture_tiny(job, source)) {
    return 1;
  }
  jint file;
  jbyteArray bytes =
      java_picture(jni, source->bytes, source->length, source->mime, &file);
  if (!bytes || !gpu_picture_wanted(job)) {
    (*jni)->DeleteLocalRef(jni, bytes);
    return 0;
  }
  (*jni)->CallVoidMethod(jni, activity, decode_picture, (jint)job, bytes,
                         (jboolean)file);
  (*jni)->DeleteLocalRef(jni, bytes);
  int failed = (*jni)->ExceptionCheck(jni);
  (*jni)->ExceptionClear(jni);
  return !failed;
}

static int picture_wake(void) {
  (*jni)->CallVoidMethod(jni, activity, wake_decoder);
  int failed = (*jni)->ExceptionCheck(jni);
  (*jni)->ExceptionClear(jni);
  return !failed;
}

/* Puts the number of the next picture into JOB, and whether the bytes that it returns
 * are the path of a file. */
JNIEXPORT jbyteArray JNICALL Java_com_ziran_app_ZxActivity_nativePictureNext(
    JNIEnv *env, jclass cls, jintArray job) {
  (void)cls;
  for (;;) {
    unsigned char *bytes;
    size_t length;
    char mime[GPU_PICTURE_MIME];
    jint next[2] = {gpu_picture_next(&bytes, &length, mime)};
    if (!next[0]) {
      return NULL;
    }
#ifdef ZIRAN_ANDROID_AVIF
    if (picture_avif(bytes, length, mime)) {
      decode_avif(next[0], bytes, length);
      gpu_picture_bytes_free(bytes, length);
      (*env)->SetIntArrayRegion(env, job, 0, 2, next);
      return NULL;
    }
#endif
    jbyteArray copy = java_picture(env, bytes, length, mime, &next[1]);
    gpu_picture_bytes_free(bytes, length);
    if (copy) {
      (*env)->SetIntArrayRegion(env, job, 0, 2, next);
      return copy;
    }
    gpu_picture_done(next[0], NULL);
  }
}

JNIEXPORT jint JNICALL Java_com_ziran_app_ZxActivity_nativePictureReduce(
    JNIEnv *env, jclass cls, jint job, jint w, jint h) {
  (void)env;
  (void)cls;
  return gpu_picture_reduce(job, w, h);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_nativePictureDone(JNIEnv *env,
                                                                       jclass cls,
                                                                       jint job,
                                                                       jobject bitmap) {
  (void)cls;
  AndroidBitmapInfo info;
  void *pixels;
  if (bitmap &&
      AndroidBitmap_getInfo(env, bitmap, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
      info.format == ANDROID_BITMAP_FORMAT_RGBA_8888 &&
      AndroidBitmap_lockPixels(env, bitmap, &pixels) == ANDROID_BITMAP_RESULT_SUCCESS) {
    gpu_picture_done(
        job, &(GpuPixels){pixels, (int)info.width, (int)info.height, info.stride, 0});
    AndroidBitmap_unlockPixels(env, bitmap);
  } else {
    gpu_picture_done(job, NULL);
  }
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimePictures(JNIEnv *env,
                                                                         jobject self) {
  assert_runtime_owner();
  (void)env;
  (void)self;
  return gpu_pictures_collect() ? JNI_TRUE : JNI_FALSE;
}

static JavaVM *java;
static jmethodID scene_lost;

/* The render thread has no pictures left for the scene it shows. */
static void ask_scene(void) {
  JNIEnv *env;
  if (java && (*java)->AttachCurrentThread(java, &env, NULL) == JNI_OK) {
    (*env)->CallVoidMethod(env, activity, scene_lost);
    (*env)->ExceptionClear(env);
    (*java)->DetachCurrentThread(java);
  }
}

static void open_pictures(JNIEnv *env) {
  scene_lost = (*env)->GetMethodID(env, activity_class, "sceneLost", "()V");
  (*env)->GetJavaVM(env, &java);
  android_gpu_ask = ask_scene;
  size_t memory = (size_t)sysconf(_SC_PHYS_PAGES) / 64 * (size_t)sysconf(_SC_PAGESIZE);
  size_t most = 44 << 20;
  gpu_pictures_open(&(GpuPictureHost){.decode = picture_decode,
                                      .wake = picture_wake,
                                      .prepare_tiles = 1,
                                      .fades = 1,
                                      .idle = memory < most ? memory : most});
}

static int prepare_picture(int id, int paged) {
  const ZxResource *resource = &machine.program.resources[id];
  AppImage source = {.bytes = resource->bytes,
                     .length = resource->length,
                     .mime = resource->mime,
                     .resource = id,
                     .paged = (unsigned short)paged};
  return gpu_picture_prepare(&source);
}

/* Packaged WebP files can supply icons or full page artwork. Check
 * the canvas dimensions before copying bytes across JNI. The worker still
 * validates the image with BitmapFactory before decoding it. */
static unsigned webp_canvas_pixels(const ZxResource *resource, unsigned limit) {
  const unsigned char *data = resource->bytes;
  if (resource->length < 30 || memcmp(data, "RIFF", 4) || memcmp(data + 8, "WEBP", 4)) {
    return 0;
  }
  unsigned width, height;
  if (!memcmp(data + 12, "VP8X", 4) && !(data[20] & 2)) {
    /* Extended WebP stores canvas dimensions minus one in 24 bits. */
    width = 1 + data[24] + (data[25] << 8) + (data[26] << 16);
    height = 1 + data[27] + (data[28] << 8) + (data[29] << 16);
  } else if (!memcmp(data + 12, "VP8L", 4) && data[20] == 0x2f) {
    width = 1 + data[21] + ((data[22] & 63) << 8);
    height = 1 + (data[22] >> 6) + (data[23] << 2) + ((data[24] & 15) << 10);
  } else if (!memcmp(data + 12, "VP8 ", 4) && !memcmp(data + 23, "\x9d\x01\x2a", 3)) {
    width = data[26] + ((data[27] & 63) << 8);
    height = data[28] + ((data[29] & 63) << 8);
  } else {
    return 0;
  }
  return width <= limit && height <= limit ? width * height : 0;
}

static unsigned png_icon_pixels(const ZxResource *resource) {
  const unsigned char *data = resource->bytes;
  if (resource->length < 24 || resource->length > 96 * 1024 ||
      memcmp(data, "\211PNG\r\n\032\n\0\0\0\rIHDR", 16) || data[16] || data[17] ||
      data[20] || data[21]) {
    return 0;
  }
  unsigned width = (data[18] << 8) | data[19];
  unsigned height = (data[22] << 8) | data[23];
  return width <= 768 && height <= 768 ? width * height : 0;
}

// Reserve a separate allowance for shared icon sheets. Their decoded sizes
// are larger than a single icon, but many controls use the same bitmap.
JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimePrepareIcons(JNIEnv *env,
                                                                         jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;

  struct IconBudget {
    unsigned count, pixels;
  } small = {16, 192 * 1024}, sheets = {4, 768 * 1024};

  // Medium artwork can exhaust the sheet slots before a large atlas is
  // reached. Give larger decodes first claim, then fill any unused slots.
  // Small icons have an independent budget and only run on the first pass.
  for (int pass = 0; pass < 2; pass++) {
    for (uint32_t id = 0; id < machine.program.resource_count && id < 512 &&
                          (sheets.count || (!pass && small.count));
         id++) {
      const ZxResource *resource = &machine.program.resources[id];
      unsigned pixels;
      if (!strcmp(resource->mime, "image/png")) {
        pixels = png_icon_pixels(resource);
      } else if (!strcmp(resource->mime, "image/webp") &&
                 resource->length <= 32 * 1024) {
        pixels = webp_canvas_pixels(resource, 512);
      } else {
        continue;
      }
      struct IconBudget *budget = pixels <= 128 * 128 ? &small : &sheets;
      int medium = pixels > 128 * 128 && pixels < 256 * 256;
      if (medium != pass || !pixels || !budget->count || pixels > budget->pixels ||
          gpu_picture_known((int)id)) {
        continue;
      }
      if (!prepare_picture((int)id, 0)) {
        return;
      }
      budget->count--;
      budget->pixels -= pixels;
    }
  }
}

#ifdef ZIRAN_GUEST_LLVM
#include "zx/guest.h"
#endif
JNIEXPORT void JNICALL
Java_com_ziran_app_ZxActivity_runtimeGuestMemoryPressure(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)env;
  (void)self;
#ifdef ZIRAN_GUEST_LLVM
  zx_guest_pressure();
#endif
}

static int scene_has_pages(void) {
  int i = scene ? scene->nimage : 0;
  while (i && !app_page_image(&scene->image[i - 1])) {
    i--;
  }
  return i > 0;
}

/* Reclaims prepared pages immediately under pressure. Requests fresh hints only on the
 * next mount, never on an animation frame of the current carousel. */
JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeTrimPictures(
    JNIEnv *env, jobject self, jboolean scarce, jboolean hidden) {
  assert_runtime_owner();
  (void)env;
  (void)self;
  if (!gpu_pictures_trim(scarce, hidden)) {
    return;
  }
  if (scene_has_pages()) {
    refresh_page_preloads = 1;
  } else {
    zx_ui_request_page_preloads(&page_preloads);
  }
}

// Hints are consumed once, after mounted neighbours have first claim on
// the worker. Do not register a page or keep its resources alive here.
static void prepare_page_preloads(void) {
  unsigned remaining = 10 * 1024 * 1024, bytes = 2 * 1024 * 1024;
  int count = page_preloads.count;
  page_preloads.count = 0;
  for (int i = 0; i < count; i++) {
    int id = page_preloads.ids[i];
    if ((uint32_t)id >= machine.program.resource_count || gpu_picture_known(id)) {
      continue;
    }
    const ZxResource *resource = &machine.program.resources[id];
    // A detailed landscape can be larger than the rest of the layers combined.
    // Allow one image up to half the batch, still charging bytes and pixels.
    if (resource->length > 1024 * 1024 || resource->length > bytes ||
        strcmp(resource->mime, "image/webp")) {
      continue;
    }
    unsigned pixels = webp_canvas_pixels(resource, 2048);
    // Explicit hints also cover small transparent layers. The icon scan
    // only handles small files and cannot guarantee these were queued.
    if (!pixels || pixels > remaining) {
      continue;
    }
    if (!prepare_picture(id, 1)) {
      return;
    }
    remaining -= pixels;
    bytes -= resource->length;
  }
}

static RadialGauge radial_gauge(const AppImage *image) {
  RadialGauge gauge;
  if (image->length != sizeof gauge) {
    zx_error("invalid radial gauge size");
  }
  memcpy(&gauge, image->bytes, sizeof gauge);
  if (!(gauge.radius >= 15 && gauge.radius <= 150 && gauge.progress >= 0 &&
        gauge.progress <= 1 && gauge.ticks >= 0 && gauge.ticks <= 1000 &&
        gauge.value >= -1 && gauge.text_size >= 0 && gauge.text_size <= 300)) {
    zx_error("invalid radial gauge geometry");
  }
  return gauge;
}

static AppClip capture_bounds;
static int capture_white;

/* Draws a text, the label of a button, an SVG or the counter of a gauge. The GPU scene
 * draws everything else itself. */
static void paint_capture(JNIEnv *env, jobject canvas, int kind, int index) {
  assert_runtime_owner();
  jni = env;
  if (kind == PaintText) {
    const AppText *t = &scene->text[index];
    const AppClip c = capture_bounds;
    char *masked = t->password ? text_input_mask(t->text) : NULL;
    jstring local, text = draw_text(masked ? masked : t->text, &local);
    free(masked);
    (*env)->CallVoidMethod(env, activity, clipped_label, canvas, text, t->x, t->y,
                           t->size, (jint)(capture_white ? 0xffffff : t->color),
                           (jint)t->weight, (jint)t->italic, c.x, c.y, c.w, c.h,
                           (jdouble)t->letter_spacing, (jint)t->decoration,
                           (jint)t->decoration_color);
    if (local) {
      (*env)->DeleteLocalRef(env, local);
    }
  } else if (kind == PaintButton) {
    const AppButton *b = &scene->button[index];
    int width = text_font_width(
        (TextFont){b->font, b->size, b->weight, b->italic, b->letter_spacing},
        b->label);
    int h = platform_text_height(b->font, b->size, b->weight, b->italic);
    jstring local, text = draw_text(b->label, &local);
    (*env)->CallVoidMethod(env, activity, label, canvas, text,
                           b->x + (b->w - width) / 2, b->y + (b->h - h) / 2, b->size,
                           (jint)(capture_white ? 0xffffff : b->foreground),
                           (jint)b->weight, (jint)b->italic,
                           (jdouble)b->letter_spacing);
    if (local) {
      (*env)->DeleteLocalRef(env, local);
    }
  } else {
    AppImage image = scene->image[index];
    if (image.svg) {
      android_svg_draw(env, activity, draw_svg, canvas, &image);
    } else if (app_load_image(&image)) {
      RadialGauge gauge = radial_gauge(&image);
      (*env)->CallVoidMethod(env, activity, draw_counter, canvas, image.x, image.y,
                             image.w, image.h, gauge.value, gauge.text_size,
                             (jint)gauge.text_color);
    }
  }
}

typedef struct {
  int x, y, w, h;
} DeviceRect;

typedef struct {
  int font, weight, italic, password, decoration, rgba;
  float size;
  unsigned long color, decoration_color;
  float letter_spacing, sx, sy;
} TextKey;

typedef struct {
  TextKey key;
  char *text;
  uint64_t hash;
  GpuImage *image;
  int left, top, width, height, mask, colored, next;
  size_t bytes;
  unsigned stamp;
} TextMask;

typedef struct {
  uint64_t key;
  int id, generation, kind;
  float sx, sy;
  GpuImage *pixels, *mask;
  int width, height, left, top, bitmap_w, bitmap_h, next;
  size_t bytes;
  unsigned stamp;
} PixelEntry;

enum { PixelsSvg, PixelsCounter };

enum {
  CaptureBuckets = 1024,
  TextBudget = 24 << 20,
  PixelBudget = 48 << 20,
  CaptureAge = 120,
  GPU_NESTING = 64
};

static struct {
  float sx, sy;
  int *slots;
  unsigned char *moved;
  size_t slot_capacity;
  jmethodID target, canvas;
  TextMask *texts;
  int text_count, text_capacity, text_buckets[CaptureBuckets];
  size_t text_bytes;
  PixelEntry *pixels;
  int pixel_count, pixel_capacity, pixel_buckets[CaptureBuckets];
  size_t pixel_bytes;
  unsigned stamp, label_generation;
  int next_label;
} capture;

static uint64_t fnv(uint64_t h, const void *bytes, size_t n) {
  const unsigned char *p = bytes;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ p[i]) * 1099511628211ull;
  }
  return h;
}

static DeviceRect device_rect(AppClip b) {
  int x0 = (int)floorf(b.x * capture.sx), y0 = (int)floorf(b.y * capture.sy);
  int x1 = (int)ceilf((b.x + b.w) * capture.sx);
  int y1 = (int)ceilf((b.y + b.h) * capture.sy);
  return (DeviceRect){x0, y0, x1 - x0, y1 - y0};
}

static int capture_slot(int kind, int index) {
  switch (kind) {
  case PaintText:
    return index;
  case PaintButton:
    return scene->ntext + index;
  case PaintRect:
    return scene->ntext + scene->nbutton + index;
  case PaintImage:
    return scene->ntext + scene->nbutton + scene->nrect + index;
  default:
    return -1;
  }
}

/* Whether the window may slide the paint AT into sight by itself. */
static int slides_along(int at) {
  const AppAhead *ahead = scene->ahead;
  for (int i = 0; ahead && i < ahead->slides; i++) {
    if (at >= ahead->slide[i].from && at < ahead->slide[i].to) {
      return 1;
    }
  }
  return 0;
}

static int index_paints(void) {
  size_t n = (size_t)scene->ntext + scene->nbutton + scene->nrect + scene->nimage;
  if (n > capture.slot_capacity) {
    int *slots = realloc(capture.slots, n * sizeof *slots);
    if (slots) {
      capture.slots = slots;
    }
    unsigned char *moved = realloc(capture.moved, n);
    if (moved) {
      capture.moved = moved;
    }
    if (!slots || !moved) {
      return 0;
    }
    capture.slot_capacity = n;
  }
  unsigned char groups[GPU_NESTING];
  int depth = 0, transformed = 0;
  for (int at = 0; at < scene->npaint; at++) {
    const AppPaint *paint = &scene->paint[at];
    if (paint->kind == PaintTransformBegin) {
      int group = app_transform_group(paint);
      if (depth < GPU_NESTING) {
        groups[depth] = (unsigned char)group;
      }
      depth++;
      transformed += group;
    } else if (paint->kind == PaintTransformEnd && depth) {
      depth--;
      transformed -= depth < GPU_NESTING && groups[depth];
    }
    int slot = capture_slot(paint->kind, paint->index);
    if (slot >= 0 && (size_t)slot < n) {
      capture.slots[slot] = at;
      capture.moved[slot] = transformed > 0 || slides_along(at);
    }
  }
  return 1;
}

static int capture_visible(int kind, int index, AppClip bounds) {
  int slot = capture_slot(kind, index);
  if (capture.moved[slot]) {
    return 1;
  }
  const AppPaint *paint = &scene->paint[capture.slots[slot]];
  AppClip view = {-1, -1, scene->w + 2, scene->h + 2};
  if (paint->clipped) {
    view = app_clip_intersect(view, paint->clip);
  }
  AppClip shown = app_clip_intersect(view, bounds);
  return shown.w > 0 && shown.h > 0;
}

static jobject capture_raster(int kind, int index, AppClip bounds, int width,
                              int height, float x, float y,
                              const unsigned char **pixels, size_t *stride) {
  if (!capture.target) {
    capture.target = (*jni)->GetMethodID(jni, activity_class, "gpuTarget",
                                         "(II)Landroid/graphics/Bitmap;");
    capture.canvas = (*jni)->GetMethodID(jni, activity_class, "gpuCanvas",
                                         "(IIFFFF)Landroid/graphics/Canvas;");
    if (!capture.target || !capture.canvas) {
      return NULL;
    }
  }
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384) {
    zx_error("GPU capture exceeds the texture limit");
  }
  jobject bitmap =
      (*jni)->CallObjectMethod(jni, activity, capture.target, width, height);
  if (!bitmap || (*jni)->ExceptionCheck(jni)) {
    return NULL;
  }
  jobject canvas = (*jni)->CallObjectMethod(jni, activity, capture.canvas, width,
                                            height, x, y, capture.sx, capture.sy);
  if (canvas && !(*jni)->ExceptionCheck(jni)) {
    capture_bounds = bounds;
    paint_capture(jni, canvas, kind, index);
  }
  if (canvas) {
    (*jni)->DeleteLocalRef(jni, canvas);
  }
  AndroidBitmapInfo info;
  void *locked = NULL;
  if (!canvas || (*jni)->ExceptionCheck(jni) ||
      AndroidBitmap_getInfo(jni, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
      info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.width < (unsigned)width ||
      info.height < (unsigned)height ||
      AndroidBitmap_lockPixels(jni, bitmap, &locked) != ANDROID_BITMAP_RESULT_SUCCESS) {
    (*jni)->DeleteLocalRef(jni, bitmap);
    return NULL;
  }
  *pixels = locked;
  *stride = info.stride;
  return bitmap;
}

static void capture_release(jobject bitmap) {
  AndroidBitmap_unlockPixels(jni, bitmap);
  (*jni)->DeleteLocalRef(jni, bitmap);
}

static int capture_command(GpuBuilder *b, int kind, int index, AppClip bounds) {
  if (bounds.w <= 0 || bounds.h <= 0 || !capture_visible(kind, index, bounds)) {
    return 1;
  }
  DeviceRect d = device_rect(bounds);
  const unsigned char *pixels;
  size_t stride;
  jobject bitmap =
      capture_raster(kind, index, bounds, d.w, d.h, d.x, d.y, &pixels, &stride);
  if (!bitmap) {
    return 0;
  }
  GpuPixels p = {pixels, d.w, d.h, stride, 0};
  int ok = gpu_builder_texture(b, &p, d.x / capture.sx, d.y / capture.sy,
                               d.w / capture.sx, d.h / capture.sy, 0, 0xffffffff);
  capture_release(bitmap);
  return ok;
}

static void text_link(void) {
  memset(capture.text_buckets, 0, sizeof capture.text_buckets);
  for (int i = 0; i < capture.text_count; i++) {
    int *bucket = &capture.text_buckets[capture.texts[i].hash % CaptureBuckets];
    capture.texts[i].next = *bucket;
    *bucket = i + 1;
  }
}

static void pixel_link(void) {
  memset(capture.pixel_buckets, 0, sizeof capture.pixel_buckets);
  for (int i = 0; i < capture.pixel_count; i++) {
    int *bucket = &capture.pixel_buckets[capture.pixels[i].key % CaptureBuckets];
    capture.pixels[i].next = *bucket;
    *bucket = i + 1;
  }
}

static void text_drop(TextMask *m) {
  capture.text_bytes -= m->bytes;
  gpu_image_release(m->image);
  free(m->text);
}

static void pixel_drop(PixelEntry *e) {
  capture.pixel_bytes -= e->bytes;
  gpu_image_release(e->pixels);
  gpu_image_release(e->mask);
}

static void capture_trim(void) {
  for (unsigned age = CaptureAge; capture.text_bytes > TextBudget; age = 0) {
    int kept = 0;
    for (int i = 0; i < capture.text_count; i++) {
      TextMask *m = &capture.texts[i];
      if (capture.stamp - m->stamp > age) {
        text_drop(m);
      } else if (kept++ != i) {
        memcpy(&capture.texts[kept - 1], m, sizeof *m);
      }
    }
    capture.text_count = kept;
    text_link();
    if (!age) {
      break;
    }
  }
  for (unsigned age = CaptureAge; capture.pixel_bytes > PixelBudget; age = 0) {
    int kept = 0;
    for (int i = 0; i < capture.pixel_count; i++) {
      PixelEntry *e = &capture.pixels[i];
      if (capture.stamp - e->stamp > age) {
        pixel_drop(e);
      } else if (kept++ != i) {
        memcpy(&capture.pixels[kept - 1], e, sizeof *e);
      }
    }
    capture.pixel_count = kept;
    pixel_link();
    if (!age) {
      break;
    }
  }
}

static void text_masks_clear(void) {
  for (int i = 0; i < capture.text_count; i++) {
    text_drop(&capture.texts[i]);
  }
  for (int i = 0; i < capture.pixel_count; i++) {
    pixel_drop(&capture.pixels[i]);
  }
  free(capture.texts);
  free(capture.pixels);
  free(capture.slots);
  free(capture.moved);
  memset(&capture, 0, sizeof capture);
}

static void text_key(TextKey *key, const AppText *t, int rgba) {
  memset(key, 0, sizeof *key);
  key->font = t->font;
  key->size = t->size;
  key->weight = t->weight;
  key->italic = t->italic;
  key->password = t->password;
  key->letter_spacing = t->letter_spacing;
  key->sx = capture.sx;
  key->sy = capture.sy;
  if (rgba) {
    key->rgba = 1;
    key->color = t->color;
    key->decoration = t->decoration;
    key->decoration_color = t->decoration ? t->decoration_color : 0;
  }
}

static TextMask *text_find(const TextKey *key, const char *text, uint64_t *hash) {
  *hash = fnv(fnv(14695981039346656037ull, key, sizeof *key), text, strlen(text));
  for (int i = capture.text_buckets[*hash % CaptureBuckets]; i;
       i = capture.texts[i - 1].next) {
    TextMask *m = &capture.texts[i - 1];
    if (m->hash == *hash && !memcmp(&m->key, key, sizeof *key) &&
        !strcmp(m->text, text)) {
      m->stamp = capture.stamp;
      return m;
    }
  }
  return NULL;
}

static TextMask *text_insert(const TextKey *key, const char *text, uint64_t hash) {
  if (capture.text_count == capture.text_capacity) {
    int capacity = capture.text_capacity ? capture.text_capacity * 2 : 256;
    TextMask *texts = realloc(capture.texts, (size_t)capacity * sizeof *texts);
    if (!texts) {
      return NULL;
    }
    capture.texts = texts;
    capture.text_capacity = capacity;
  }
  char *copy = strdup(text);
  if (!copy) {
    return NULL;
  }
  TextMask *m = &capture.texts[capture.text_count];
  memset(m, 0, sizeof *m);
  memcpy(&m->key, key, sizeof *key);
  m->text = copy;
  m->hash = hash;
  m->stamp = capture.stamp;
  int *bucket = &capture.text_buckets[hash % CaptureBuckets];
  m->next = *bucket;
  *bucket = ++capture.text_count;
  return m;
}

#if ZIRAN_ANDROID_FRAME_TIMING
#include <android/log.h>

/* The runtime thread captures one visible scene at a time. Offscreen pages
 * use the original callbacks. Report totals once, after submitting the scene. */
static struct CaptureWork {
  double text, images, controls;
  unsigned labels, masks, pictures, widgets;
} capture_work;
#endif

static TextMask *text_render(const TextKey *key, const AppText *t, int kind, int index,
                             uint64_t hash, int white, int speculative) {
#if ZIRAN_ANDROID_FRAME_TIMING
  capture_work.masks++;
#endif
  char *masked = t->password ? text_input_mask(t->text) : NULL;
  if (t->password && !masked) {
    return NULL;
  }
  TextFont font = {t->font, t->size, t->weight, t->italic, t->letter_spacing};
  int w = text_font_width(font, masked ? masked : t->text);
  int h = platform_text_height(t->font, t->size, t->weight, t->italic);
  free(masked);
  int pad = (int)ceilf(t->size) + 2;
  int ox = (int)ceilf(pad * capture.sx), oy = (int)ceilf(pad * capture.sy);
  int width = ox + (int)ceilf((w + pad) * capture.sx);
  int height = oy + (int)ceilf((h + pad) * capture.sy);
  if (speculative && (width <= 0 || height <= 0 || width > 1024 || height > 256 ||
                      width * height > 65536 || input_waiting())) {
    return NULL;
  }
  AppClip bounds = {t->x - pad, t->y - pad, w + 2 * pad, h + 2 * pad};
  const unsigned char *pixels;
  size_t stride;
  capture_white = white;
  jobject bitmap =
      capture_raster(kind, index, bounds, width, height, t->x * capture.sx - ox,
                     t->y * capture.sy - oy, &pixels, &stride);
  capture_white = 0;
  if (!bitmap) {
    return NULL;
  }
  TextInk ink = text_ink(pixels, stride, width, height);
  int x0 = ink.left, y0 = ink.top, x1 = ink.right, y1 = ink.bottom;
  int colored = white && !ink.mono;
  int iw = x1 - x0, ih = y1 - y0;
  GpuImage *image = NULL;
  if (!colored && iw > 0 && ih > 0) {
    const unsigned char *origin = pixels + (size_t)y0 * stride + (size_t)x0 * 4;
    if (white) {
      unsigned char *alpha = malloc((size_t)iw * ih);
      if (alpha) {
        text_alpha(alpha, origin, stride, iw, ih);
        image = gpu_image_take(alpha, iw, ih, 1);
      }
    } else {
      /* Color pixels belong to the reusable Canvas bitmap. */
      image = gpu_image_create(&(GpuPixels){origin, iw, ih, stride, 0});
    }
    if (!image) {
      capture_release(bitmap);
      return NULL;
    }
  }
  capture_release(bitmap);
  /* A failed allocation must not cache a visible label as empty. */
  TextMask *m = text_insert(key, t->text, hash);
  if (!m) {
    gpu_image_release(image);
    return NULL;
  }
  m->colored = colored;
  if (image) {
    m->image = image;
    m->mask = white;
    m->left = x0 - ox;
    m->top = y0 - oy;
    m->width = iw;
    m->height = ih;
    m->bytes = (size_t)iw * ih * (white ? 1 : 4);
    capture.text_bytes += m->bytes;
  }
  return m;
}

static const TextMask *text_mask(const AppText *t, int kind, int index) {
  TextKey key;
  uint64_t hash;
  TextMask *m;
  if (!t->decoration) {
    text_key(&key, t, 0);
    m = text_find(&key, t->text, &hash);
    if (!m) {
      m = text_render(&key, t, kind, index, hash, 1, 0);
    }
    if (!m || !m->colored) {
      return m;
    }
  }
  text_key(&key, t, 1);
  m = text_find(&key, t->text, &hash);
  return m ? m : text_render(&key, t, kind, index, hash, 0, 0);
}

/* Sliding a list exposes labels outside the static clip. Use spare time
 * on existing frames to populate the ordinary mask cache. Never hold an
 * AppText pointer across layout or ask the host for another frame. */
static void prepare_labels(void) {
  if (!scene || !capture.sx || capture.text_bytes >= TextBudget * 3 / 4 ||
      (scene->ahead && scene->ahead->slides)) {
    return;
  }
  if (capture.label_generation != scene_generation) {
    capture.label_generation = scene_generation;
    capture.next_label = 0;
  }
  if (capture.next_label >= scene->ntext) {
    return;
  }
  double start = zx_frame_clock();
  int before = capture.text_count;
  for (int scanned = 0; scanned < 64 && capture.next_label < scene->ntext; scanned++) {
    if (input_waiting() || capture.text_count - before >= 3 ||
        zx_frame_clock() - start >= 1.5) {
      break;
    }
    int index = capture.next_label++;
    const AppText *t = &scene->text[index];
    if (!t->text || !*t->text || t->password || t->decoration || t->size > 48 ||
        t->y < -4.0 * scene->h || t->y > 5.0 * scene->h ||
        strnlen(t->text, 129) > 128) {
      continue;
    }
    TextKey key;
    uint64_t hash;
    text_key(&key, t, 0);
    if (!text_find(&key, t->text, &hash) && !input_waiting()) {
      if (!text_render(&key, t, PaintText, index, hash, 1, 1)) {
        break;
      }
    }
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  if (capture.text_count != before) {
    zx_ui_frame_span("labels", start);
  }
#endif
}

/* Draws T, the text of paint command INDEX of KIND, from its cached mask. */
static int capture_label(GpuBuilder *b, const AppText *t, int kind, int index) {
  if (!t->text || !t->text[0]) {
    return 1;
  }
  int pad = (int)ceilf(t->size) + 2;
  int line = platform_text_height(t->font, t->size, t->weight, t->italic);
  AppClip near = t->clip_w > 0
                     ? (AppClip){t->clip_x, t->clip_y, t->clip_w, t->clip_h}
                     : (AppClip){-(1 << 20), t->y - pad, 1 << 21, line + 2 * pad};
  if (!capture_visible(kind, index, near)) {
    return 1;
  }
  const TextMask *m = text_mask(t, kind, index);
  if (!m) {
    return 0;
  }
  if (!m->image) {
    return 1;
  }
  int x = (int)lroundf(t->x * capture.sx) + m->left;
  int y = (int)lroundf(t->y * capture.sy) + m->top;
  DeviceRect shown = {x, y, m->width, m->height};
  if (t->clip_w > 0) {
    DeviceRect clip =
        device_rect((AppClip){t->clip_x, t->clip_y, t->clip_w, t->clip_h});
    int left = shown.x > clip.x ? shown.x : clip.x;
    int top = shown.y > clip.y ? shown.y : clip.y;
    int right =
        shown.x + shown.w < clip.x + clip.w ? shown.x + shown.w : clip.x + clip.w;
    int bottom =
        shown.y + shown.h < clip.y + clip.h ? shown.y + shown.h : clip.y + clip.h;
    if (right <= left || bottom <= top) {
      return 1;
    }
    shown = (DeviceRect){left, top, right - left, bottom - top};
  }
  AppClip logical = {
      (int)floorf(shown.x / capture.sx), (int)floorf(shown.y / capture.sy),
      (int)ceilf(shown.w / capture.sx) + 1, (int)ceilf(shown.h / capture.sy) + 1};
  if (!capture_visible(kind, index, logical)) {
    return 1;
  }
  float u0 = (float)(shown.x - x) / m->width, v0 = (float)(shown.y - y) / m->height;
  float u1 = (float)(shown.x + shown.w - x) / m->width;
  float v1 = (float)(shown.y + shown.h - y) / m->height;
  float lx = shown.x / capture.sx, ly = shown.y / capture.sy;
  float lw = shown.w / capture.sx, lh = shown.h / capture.sy;
  if (m->mask) {
    return gpu_builder_glyph_image(b, m->image, lx, ly, lw, lh, t->color, u0, v0, u1,
                                   v1);
  }
  return gpu_builder_image(b, m->image, lx, ly, lw, lh, 0, 0xffffffff, u0, v0, u1, v1);
}

/* Set while a page nobody sees yet is rastered. */
static int capture_ahead;

static int capture_text(void *user, GpuBuilder *b, const AppText *t) {
  (void)user;
  if (capture_ahead && input_waiting()) {
    return 1;
  }
  return capture_label(b, t, PaintText, (int)(t - scene->text));
}

static PixelEntry *pixel_find(uint64_t key, int id, int generation, int kind) {
  for (int i = capture.pixel_buckets[key % CaptureBuckets]; i;
       i = capture.pixels[i - 1].next) {
    PixelEntry *e = &capture.pixels[i - 1];
    if (e->key == key && e->id == id && e->generation == generation &&
        e->kind == kind && e->sx == capture.sx && e->sy == capture.sy) {
      e->stamp = capture.stamp;
      return e;
    }
  }
  return NULL;
}

static PixelEntry *pixel_insert(uint64_t key, int id, int generation, int kind) {
  if (capture.pixel_count == capture.pixel_capacity) {
    int capacity = capture.pixel_capacity ? capture.pixel_capacity * 2 : 64;
    PixelEntry *pixels = realloc(capture.pixels, (size_t)capacity * sizeof *pixels);
    if (!pixels) {
      return NULL;
    }
    capture.pixels = pixels;
    capture.pixel_capacity = capacity;
  }
  PixelEntry *e = &capture.pixels[capture.pixel_count];
  memset(e, 0, sizeof *e);
  e->key = key;
  e->id = id;
  e->generation = generation;
  e->kind = kind;
  e->sx = capture.sx;
  e->sy = capture.sy;
  e->stamp = capture.stamp;
  int *bucket = &capture.pixel_buckets[key % CaptureBuckets];
  e->next = *bucket;
  *bucket = ++capture.pixel_count;
  return e;
}

static GpuImage *locked_image(const unsigned char *pixels, int width, int height,
                              size_t stride, int mask) {
  if (!mask) {
    return gpu_image_create(&(GpuPixels){pixels, width, height, stride, 0});
  }
  unsigned char *alpha = malloc((size_t)width * height);
  if (!alpha) {
    return NULL;
  }
  text_alpha(alpha, pixels, stride, width, height);
  GpuImage *image =
      gpu_image_create(&(GpuPixels){alpha, width, height, (size_t)width, 1});
  free(alpha);
  return image;
}

static int capture_svg(GpuBuilder *b, const AppImage *image) {
  const SvgImage *svg = image->svg;
  uint64_t key = fnv(14695981039346656037ull, &svg->count, sizeof svg->count);
  float stroke = 0;
  for (size_t i = 0; i < svg->count; i++) {
    const SvgPath *p = &svg->paths[i];
    float header[] = {(float)p->count, (float)p->ellipse, (float)p->closed,
                      p->stroke_width};
    int32_t style[] = {(int32_t)p->fill, (int32_t)p->stroke, p->cap, p->join};
    key = fnv(key, header, sizeof header);
    key = fnv(key, style, sizeof style);
    key = fnv(key, p->points, p->count * sizeof *p->points);
    stroke = p->stroke && p->stroke_width > stroke ? p->stroke_width : stroke;
  }
  int pad = (int)ceilf(stroke / 2) + 1;
  int size[] = {image->w, image->h};
  key = fnv(key, size, sizeof size);
  AppClip bounds = {image->x - pad, image->y - pad, image->w + 2 * pad,
                    image->h + 2 * pad};
  if (image->w <= 0 || image->h <= 0 ||
      !capture_visible(PaintImage, (int)(image - scene->image), bounds)) {
    return 1;
  }
  PixelEntry *e = pixel_find(key, 0, 0, PixelsSvg);
  if (!e) {
    int width = (int)ceilf(bounds.w * capture.sx);
    int height = (int)ceilf(bounds.h * capture.sy);
    const unsigned char *pixels;
    size_t stride;
    jobject bitmap =
        capture_raster(PaintImage, (int)(image - scene->image), bounds, width, height,
                       bounds.x * capture.sx, bounds.y * capture.sy, &pixels, &stride);
    if (!bitmap) {
      return 0;
    }
    GpuImage *made = locked_image(pixels, width, height, stride, 0);
    capture_release(bitmap);
    e = made ? pixel_insert(key, 0, 0, PixelsSvg) : NULL;
    if (!e) {
      gpu_image_release(made);
      return 0;
    }
    e->pixels = made;
    e->bitmap_w = width;
    e->bitmap_h = height;
    e->bytes = (size_t)width * height * 4;
    capture.pixel_bytes += e->bytes;
  }
  float x = lroundf(bounds.x * capture.sx) / capture.sx;
  float y = lroundf(bounds.y * capture.sy) / capture.sy;
  return gpu_builder_image(b, e->pixels, x, y, e->bitmap_w / capture.sx,
                           e->bitmap_h / capture.sy, 0, 0xffffffff, 0, 0, 1, 1);
}

static int capture_box(void *user, GpuBuilder *b, const AppRect *r) {
  (void)user;
  int pad = (r->border + 1) / 2 + 1;
  return capture_command(
      b, PaintRect, (int)(r - scene->rect),
      (AppClip){r->x - pad, r->y - pad, r->w + 2 * pad, r->h + 2 * pad});
}

static int capture_button(void *user, GpuBuilder *b, const AppButton *r) {
  (void)user;
  int index = (int)(r - scene->button);
  if (r->appearance.kind) {
    int pad = (r->border + 1) / 2 + 1;
    return capture_command(
        b, PaintButton, index,
        (AppClip){r->x - pad, r->y - pad, r->w + 2 * pad, r->h + 2 * pad});
  }
  if (!r->label) {
    return 1;
  }
  TextFont font = {r->font, r->size, r->weight, r->italic, r->letter_spacing};
  int width = text_font_width(font, r->label);
  int height = platform_text_height(r->font, r->size, r->weight, r->italic);
  AppText label = {.text = r->label,
                   .x = r->x + (r->w - width) / 2,
                   .y = r->y + (r->h - height) / 2,
                   .size = r->size,
                   .font = r->font,
                   .weight = r->weight,
                   .italic = r->italic,
                   .letter_spacing = r->letter_spacing,
                   .color = r->foreground};
  return capture_label(b, &label, PaintButton, index);
}

/* The dial is shapes. Only its counter is a bitmap, kept while it reads the same. */
static int capture_gauge(GpuBuilder *b, const AppImage *image,
                         const AppImage *resolved) {
  RadialGauge gauge = radial_gauge(resolved);
  int index = (int)(image - scene->image);
  app_image_result(resolved, 1);
  if (!capture_visible(PaintImage, index,
                       (AppClip){image->x, image->y, image->w, image->h})) {
    return 1;
  }
  if (!gpu_builder_gauge(b, &gauge, (float)image->x, (float)image->y, (float)image->w,
                         (float)image->h)) {
    return 0;
  }
  if (gauge.value < 0 || gauge.text_size <= 0) {
    return 1;
  }
  int height = (int)ceilf(gauge.text_size * 1.5f * (float)image->h / 300);
  AppClip bounds = {image->x, image->y + (image->h - height) / 2, image->w, height};
  int number[] = {gauge.value, image->w, image->h, (int)(gauge.text_color >> 24)};
  uint64_t key = fnv(14695981039346656037ull, number, sizeof number);
  key = fnv(key, &gauge.text_size, sizeof gauge.text_size);
  PixelEntry *e = pixel_find(key, 0, 0, PixelsCounter);
  if (!e) {
    int w = (int)ceilf(bounds.w * capture.sx), h = (int)ceilf(bounds.h * capture.sy);
    const unsigned char *pixels;
    size_t stride;
    jobject bitmap =
        capture_raster(PaintImage, index, bounds, w, h, bounds.x * capture.sx,
                       bounds.y * capture.sy, &pixels, &stride);
    if (!bitmap) {
      return 0;
    }
    GpuImage *made = locked_image(pixels, w, h, stride, 1);
    capture_release(bitmap);
    e = made ? pixel_insert(key, 0, 0, PixelsCounter) : NULL;
    if (!e) {
      gpu_image_release(made);
      return 0;
    }
    e->mask = made;
    e->bitmap_w = w;
    e->bitmap_h = h;
    e->bytes = (size_t)w * h;
    capture.pixel_bytes += e->bytes;
  }
  return gpu_builder_glyph_image(
      b, e->mask, lroundf(bounds.x * capture.sx) / capture.sx,
      lroundf(bounds.y * capture.sy) / capture.sy, e->bitmap_w / capture.sx,
      e->bitmap_h / capture.sy, gauge.text_color & 0xffffff, 0, 0, 1, 1);
}

static int capture_image(void *user, GpuBuilder *b, const AppImage *image) {
  (void)user;
  if (capture_ahead && input_waiting()) {
    return 1;
  }
  if (image->svg) {
    return capture_svg(b, image);
  }
  AppImage resolved = *image;
  if (!app_load_picture(&resolved)) {
    return gpu_picture_missing(b, image);
  }
  if (resolved.resource < 0 && !strcmp(resolved.mime, RADIAL_GAUGE_MIME)) {
    return capture_gauge(b, image, &resolved);
  }
  if (!gpu_picture_capture(b, &resolved)) {
    zx_error("%s", gpu_pictures_error());
  }
  return 1;
}

#if ZIRAN_ANDROID_FRAME_TIMING
static int timed_text(void *user, GpuBuilder *b, const AppText *text) {
  double start = zx_frame_clock();
  int ok = capture_text(user, b, text);
  capture_work.text += zx_frame_clock() - start;
  capture_work.labels++;
  return ok;
}

static int timed_image(void *user, GpuBuilder *b, const AppImage *image) {
  double start = zx_frame_clock();
  int ok = capture_image(user, b, image);
  capture_work.images += zx_frame_clock() - start;
  capture_work.pictures++;
  return ok;
}

static int timed_box(void *user, GpuBuilder *b, const AppRect *box) {
  double start = zx_frame_clock();
  int ok = capture_box(user, b, box);
  capture_work.controls += zx_frame_clock() - start;
  capture_work.widgets++;
  return ok;
}

static int timed_button(void *user, GpuBuilder *b, const AppButton *button) {
  double start = zx_frame_clock();
  int ok = capture_button(user, b, button);
  capture_work.controls += zx_frame_clock() - start;
  capture_work.widgets++;
  return ok;
}
#endif

static int capture_editor(void *user, GpuBuilder *b, const AppEditor *r) {
  (void)user;
  (void)b;
  (void)r;
  return 1;
}

static void *capture_three(void *user, const AppImage *image) {
  (void)user;
  return android_scene3d_capture ? android_scene3d_capture(jni, image) : NULL;
}

static void release_three(void *user, void *frame) {
  (void)user;
  android_scene3d_release(frame);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_nativeGpuTrim(JNIEnv *env,
                                                                   jobject self) {
  (void)env;
  (void)self;
  if (android_scene3d_trim) {
    android_scene3d_trim();
  }
  android_gpu_trim();
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_nativeGpuSurface(JNIEnv *env,
                                                                      jobject self,
                                                                      jobject surface) {
  (void)self;
  android_gpu_surface(env, surface);
}

/* Read-only presentation state; callable by the UI thread during launch. */
JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_nativeGpuPresented(
    JNIEnv *env, jobject self, jint width, jint height) {
  (void)env;
  (void)self;
  return android_gpu_presented(width, height) ? JNI_TRUE : JNI_FALSE;
}

/* Rasters the texts and pictures of a page nobody sees yet. */
static void capture_prepared(const App *page) {
  const App *shown = scene;
  if (!capture.sx) {
    return;
  }
  scene = page;
  if (index_paints()) {
    gpu_pictures_begin(page, capture.sx, 0);
    capture.stamp++;
    GpuCapture provider = {.text = capture_text,
                           .image = capture_image,
                           .box = capture_box,
                           .button = capture_button,
                           .editor = capture_editor,
                           .retain_three = capture_three,
                           .release_three = release_three,
                           .scale = capture.sx};
    char error[256];
    capture_ahead = 1;
    GpuScene *frame = gpu_scene_capture(scene, &provider, error, sizeof error);
    capture_ahead = 0;
    if (!frame && !(*jni)->ExceptionCheck(jni)) {
      zx_error("%s", error);
    }
    capture_trim();
    /* The scene keeps its picture references: the GPU view draws it offscreen
     * while nobody visits the page. */
    android_gpu_warm(frame);
  }
  scene = shown;
}

JNIEXPORT jint JNICALL Java_com_ziran_app_ZxActivity_nativeGpuCapture(JNIEnv *env,
                                                                      jobject self,
                                                                      jint width,
                                                                      jint height) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  /* The GPU thread moves contents on between frames. A view of the system can't
   * follow that, so both take the places of this frame. */
  Bundle *b = bundle_active();
  if (b && &b->scene == scene && native_view_next(b, -1) >= 0) {
    b->scene.ahead = NULL;
  }
  if (!scene || width <= 0 || height <= 0 || !index_paints()) {
    return -1;
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  double capture_start = zx_frame_clock();
#endif
  capture.sx = (float)width / scene->w;
  capture.sy = (float)height / scene->h;
  gpu_pictures_begin(scene, capture.sx, 1);
  if (refresh_page_preloads && !scene_has_pages()) {
    refresh_page_preloads = 0;
    zx_ui_request_page_preloads(&page_preloads);
  }
  static int level;
  if (!level) {
    level = android_get_device_api_level();
  }
  zx_ui_edge_glow(capture.sx);
  zx_ui_edge_stretch(level >= 31);
  capture.stamp++;
  GpuCapture provider = {.text = capture_text,
                         .image = capture_image,
                         .box = capture_box,
                         .button = capture_button,
                         .editor = capture_editor,
                         .retain_three = capture_three,
                         .release_three = release_three,
                         .scale = capture.sx};
#if ZIRAN_ANDROID_FRAME_TIMING
  capture_work = (struct CaptureWork){0};
  provider.text = timed_text;
  provider.image = timed_image;
  provider.box = timed_box;
  provider.button = timed_button;
#endif
  char error[256];
  if (android_scene3d_window) {
    android_scene3d_window(1);
  }
  GpuScene *frame = gpu_scene_capture(scene, &provider, error, sizeof error);
  if (android_scene3d_window) {
    android_scene3d_window(0);
  }
  capture_trim();
  if (!frame) {
    if (!(*env)->ExceptionCheck(env)) {
      zx_error("%s", error);
    }
    return -1;
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  zx_ui_frame_span("capture", capture_start);
#endif
#if ZIRAN_ANDROID_INPUT_TIMING
  android_gpu_submit(frame, android_input_capture(&input_timing));
#else
  android_gpu_submit(frame);
#endif
#if ZIRAN_ANDROID_FRAME_TIMING
  /* Same monotonic start as the parent span. Durations are disjoint sums,
   * not timestamps. Masks count attempts, including colored label retries. */
  __android_log_print(ANDROID_LOG_INFO, "ZX_UI_WORK",
                      "ZX_CAPTURE\t%.0f\t%.0f\t%.0f\t%.0f\t%u\t%u\t%u\t%u",
                      capture_start * 1e6, capture_work.text * 1e6,
                      capture_work.images * 1e6, capture_work.controls * 1e6,
                      capture_work.labels, capture_work.pictures, capture_work.widgets,
                      capture_work.masks);
#endif
  if (android_scene3d_page) {
    int canvases = 0;
    for (int i = 0; i < scene->nimage; i++) {
      canvases += scene->image[i].scene3d != NULL;
    }
    if (android_scene3d_page(canvases)) {
      android_gpu_settle();
    }
  }
  gpu_pictures_end(scene);
  prepare_page_preloads();
  return (jint)scene->bg;
}

/* The existing semantic tree is shared with the renderer and assistive tools. */
JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimeDismiss(JNIEnv *env,
                                                                        jobject self) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  return zx_ui_back() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jobjectArray JNICALL Java_com_ziran_app_ZxActivity_runtimeNode(JNIEnv *env,
                                                                         jobject self,
                                                                         jint id) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  if (!scene || a11y_build(bundle_active()) < 0) {
    return NULL;
  }
  const A11yNode *node = a11y_node(id);
  if (!node) {
    return NULL;
  }
  char bounds[96], parent[24], flags[24];
  size_t at = 0, room = (size_t)node->nkids * 12 + 1;
  char *children = calloc(room, 1);
  if (!children) {
    return NULL;
  }
  for (int i = 0; i < node->nkids; i++) {
    at +=
        (size_t)snprintf(children + at, room - at, "%s%d", i ? "," : "", node->kids[i]);
  }
  AppClip box = {node->x, node->y, node->w, node->h};
  const Bundle *b = bundle_active();
  if (id > 0 && node->source >= 0 && node->source < b->nnode) {
    /* What a list hides is not on the screen for Android either. */
    const Node *source = &b->node[node->source];
    if (source->clipped && !source->transformed) {
      box = app_clip_intersect(box, source->clip);
    }
  }
  snprintf(bounds, sizeof bounds, "%d,%d,%d,%d", box.x, box.y, box.w > 0 ? box.w : 0,
           box.h > 0 ? box.h : 0);
  snprintf(parent, sizeof parent, "%d", node->parent);
  snprintf(flags, sizeof flags, "%u", node->flags);
  char min[32] = "", max[32] = "", now[32] = "";
  if (node->flags & A11Y_RANGE) {
    snprintf(min, sizeof min, "%.17g", node->range_min);
    snprintf(max, sizeof max, "%.17g", node->range_max);
    snprintf(now, sizeof now, "%.17g", node->range_value);
  }
  const char *values[] = {
      node->name, node->role, node->value,    node->placeholder, children,
      flags,      bounds,     parent,         node->id_attr,     min,
      max,        now,        node->haspopup, node->description};
  ZxValue actions = access_items(access_record(node));
  size_t count = actions.type == ZX_ARRAY ? actions.heap->length : 0;
  jobjectArray result = (*env)->NewObjectArray(
      env, 14 + 2 * count, (*env)->FindClass(env, "java/lang/String"), NULL);
  if (!result) {
    free(children);
    return NULL;
  }
  for (int i = 0; i < 14; i++) {
    jstring value = java_text(values[i] ? values[i] : "");
    (*env)->SetObjectArrayElement(env, result, i, value);
    (*env)->DeleteLocalRef(env, value);
  }
  /* Append id/label pairs. Keep labels as UTF-16, including non-BMP text. */
  for (size_t i = 0; i < count; i++) {
    ZxValue item = actions.heap->items[i];
    if (item.type != ZX_OBJECT) {
      continue;
    }
    int action = access_action_id(zx_ui_get(item, "name"));
    if (!action) {
      continue;
    }
    char number[24];
    snprintf(number, sizeof number, "%d", action);
    jstring key = (*env)->NewStringUTF(env, number);
    ZxValue label = zx_ui_get(item, "label");
    jstring text = label.type == ZX_STRING
                       ? (*env)->NewString(env, label.heap->text, label.heap->length)
                       : (*env)->NewStringUTF(env, "");
    (*env)->SetObjectArrayElement(env, result, 14 + 2 * i, key);
    (*env)->SetObjectArrayElement(env, result, 15 + 2 * i, text);
    (*env)->DeleteLocalRef(env, key);
    (*env)->DeleteLocalRef(env, text);
  }
  free(children);
  return result;
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimeRange(
    JNIEnv *env, jobject self, jint id, jdouble value, jint direction) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  if (!scene || a11y_build(bundle_active()) < 0) {
    return JNI_FALSE;
  }
  const A11yNode *node = a11y_node(id);
  if (!node || (node->flags & (A11Y_DISABLED | A11Y_INERT))) {
    return JNI_FALSE;
  }
  if (direction && perform_access_action(node, direction > 0 ? 4096 : 8192)) {
    return JNI_TRUE;
  }
  if (direction && (node->flags & (A11Y_SCROLL_BACK | A11Y_SCROLL_ON))) {
    return zx_ui_scroll_view(node->source, direction) ? JNI_TRUE : JNI_FALSE;
  }
  if (!(node->flags & A11Y_RANGE) || !node->role || strcmp(node->role, "slider") ||
      !node->id_attr) {
    return JNI_FALSE;
  }
  Bundle *b = bundle_active();
  for (int i = 0; i < b->nnode; i++) {
    for (int k = 0; k < b->node[i].nsem; k++) {
      const SemAttr *a = &b->node[i].sem[k];
      if (a->key == SEM_ID && a->type == SEM_STRING && !strcmp(a->str, node->id_attr)) {
        return zx_ui_range(i, value, direction) ? JNI_TRUE : JNI_FALSE;
      }
    }
  }
  return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimeAction(JNIEnv *env,
                                                                       jobject self,
                                                                       jint id,
                                                                       jint action) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  if (!scene || a11y_build(bundle_active()) < 0) {
    return JNI_FALSE;
  }
  const A11yNode *node = a11y_node(id);
  if (!node || (node->flags & (A11Y_DISABLED | A11Y_INERT))) {
    return JNI_FALSE;
  }
  if (perform_access_action(node, action)) {
    return JNI_TRUE;
  }
  if (action == 16 && (node->flags & (A11Y_CLICKABLE | A11Y_FOCUSABLE))) {
    // A multiline field's center can be outside the viewport. Activate the
    // actual editor without synthesizing a tap or moving an existing caret.
    if (node->role && !strcmp(node->role, "textbox") && node->source >= 0 &&
        node->source < bundle_active()->nnode) {
      const Node *source = &bundle_active()->node[node->source];
      if (ui_node_tag(source, "textarea") || ui_node_tag(source, "input")) {
        return zx_ui_activate(node->source) ? JNI_TRUE : JNI_FALSE;
      }
    }
    if (node->click_event != 0xffff) {
      return zx_ui_activate(node->click_arg) ? JNI_TRUE : JNI_FALSE;
    }
    zx_ui_click(node->x + node->w / 2, node->y + node->h / 2);
    return JNI_TRUE;
  }
  if (action == 64) {
    return a11y_set_focus(id) >= 0;
  }
  if (action == 128) {
    return a11y_clear_focus() >= 0;
  }
  return JNI_FALSE;
}
