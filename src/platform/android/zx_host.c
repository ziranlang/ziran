/* Android's platform widgets and Canvas host the same checked ZX UI as X11. */
#include <android/asset_manager_jni.h>
#include <android/bitmap.h>
#include <android/configuration.h>
#include <android/looper.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#include <jni.h>
#include <pthread.h>
#include <assert.h>
#include "../../../modules/host/android.h"
#include "ui/text_layout.h"
#include "ui/radial_gauge.h"
#include <math.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <unistd.h>
#include "../../zx/ui.h"
#include "../../accessibility.h"
#include "../../platform.h"
#include "../../ui/text_input.h"
#include "../../ui/scroll.h"
#include "../../ui/masks.h"
#include "../../ui/css/gradient.h"
#include "../../ui/css/border.h"
#include "svg.h"
#include "gpu.h"
#ifdef ZIRAN_ANDROID_RUNNER
#include "zx/launch.h"
#include "zx/image.h"
#include "zx/json.h"
#endif

/* Supplied only by the Three Android native provider. */
void *android_scene3d_capture(JNIEnv *, const AppImage *) __attribute__((weak));
void android_scene3d_release(void *) __attribute__((weak));
void android_scene3d_capture_reset(void) __attribute__((weak));

static jmethodID shadow;
static ZxRuntime machine;
static pthread_t runtime_owner;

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
static int pan_index = -1;
static unsigned pan_generation;
static int pan_eligible;
// Bounds are paint indices, never pointers into a live image provider.
static unsigned scene_generation;
static int live_from = -1, live_to;
static jmethodID measure, height, invalidate, invalidate_pan, box, label, clipped_label;
static jmethodID register_image, create_rgba, prepare_image, restore_image, draw_image,
    drop_image, draw_svg, draw_gauge;
static jmethodID backdrop, gradient_tile, gradient_strip;
static jmethodID begin_frame;
static jmethodID paint_clip;
static jmethodID paint_layer;
static jmethodID paint_transform;
static jmethodID picture_available, picture_configure, picture_enter;
static jmethodID playback_configure, screen_on, accessibility_enabled, sample_tilt;
static ZxValue picture_callback, picture_action;
static ZxValue playback_callback;
static ZxRoots picture_callback_root, picture_action_root;
static ZxRoots playback_callback_root;
static int picture_enabled;
static unsigned char *loaded_images;
static int dynamic_images[7];
static int page_images[MAX_IMAGE], page_image_count;
static ZxPagePreloads page_preloads;
static int refresh_page_preloads;
static unsigned input_modifiers;
static int dispatching_frame;
static int wake_queue = -1, wake_pending;
static jmethodID schedule_wake;
void zx_data_prepare(ZxRuntime *);
void zx_host_prepare(ZxRuntime *);
void zx_native_bind(ZxRuntime *);

static jstring java_text(const char *s) {
  ZxValue text = zx_utf8(&machine, s);
  return (*jni)->NewString(jni, text.heap->text, (jsize)text.heap->length);
}

static ZxValue from_java(jstring s) {
  const jchar *text = (*jni)->GetStringChars(jni, s, NULL);
  ZxValue value = zx_string(&machine, text, (size_t)(*jni)->GetStringLength(jni, s));
  (*jni)->ReleaseStringChars(jni, s, text);
  return value;
}

/* Layout measures the same short labels on several passes, then Canvas draws
 * them. Keep bounded copies, never pointers into a previous layout's pool. */
enum { TEXT_SLOTS = 256, FONT_SLOTS = 32, LABEL_BYTES = 96 };

typedef struct {
  int size, weight, italic, width;
} LabelWidth;

typedef struct {
  char bytes[LABEL_BYTES];
  jstring string;
  int points, measured;
  LabelWidth widths[2];
} Label;

static Label labels[TEXT_SLOTS];

static struct {
  int valid, size, weight, italic, value;
} heights[FONT_SLOTS];

static Label *short_label(const char *s) {
  uint32_t hash = 2166136261u;
  int points = 0, ascii = 1;
  size_t n = 0;
  for (; s[n]; n++) {
    if (n == LABEL_BYTES - 1) {
      return NULL;
    }
    unsigned char c = (unsigned char)s[n];
    hash = (hash ^ c) * 16777619u;
    ascii &= c < 128;
    points += (c & 0xc0) != 0x80;
  }
  Label *entry = &labels[hash % TEXT_SLOTS];
  // Colliding buttons on one screen would otherwise evict each other on
  // every layout pass. There are no holes until the entire table resets.
  for (unsigned offset = 0; offset < 4; offset++) {
    Label *candidate = &labels[(hash + offset) % TEXT_SLOTS];
    if (!candidate->string) {
      entry = candidate;
      break;
    }
    if (!strcmp(candidate->bytes, s)) {
      return candidate;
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
  entry->points = points;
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

int platform_text_width(int font, int size, int weight, int italic, float spacing,
                        const char *s) {
  (void)font;
  Label *entry = short_label(s);
  if (entry) {
    // A destination name often appears both in the tab bar and in the page.
    int extra = (int)lroundf(entry->points * spacing);
    for (int i = 0; i < entry->measured; i++) {
      const LabelWidth *cached = &entry->widths[i];
      if (cached->size == size && cached->weight == weight &&
          cached->italic == italic) {
        return cached->width + extra;
      }
    }
    int width = (*jni)->CallIntMethod(jni, activity, measure, entry->string, size,
                                      weight, italic);
    if (entry->measured) {
      entry->widths[1] = entry->widths[0];
    }
    entry->widths[0] = (LabelWidth){size, weight, italic, width};
    entry->measured = entry->measured ? 2 : 1;
    return width + extra;
  }
  size_t points = 0;
  for (const unsigned char *point = (const unsigned char *)s; *point; point++) {
    points += (*point & 0xc0) != 0x80;
  }
  jstring text = java_text(s);
  int width = (*jni)->CallIntMethod(jni, activity, measure, text, size, weight, italic);
  (*jni)->DeleteLocalRef(jni, text);
  return width + (int)lroundf(points * spacing);
}

int platform_text_height(int font, int size, int weight, int italic) {
  (void)font;
  size_t i =
      ((unsigned)size * 31u + (unsigned)weight * 7u + (unsigned)italic) % FONT_SLOTS;
  if (!heights[i].valid || heights[i].size != size || heights[i].weight != weight ||
      heights[i].italic != italic) {
    heights[i].value =
        (*jni)->CallIntMethod(jni, activity, height, size, weight, italic);
    heights[i].size = size;
    heights[i].weight = weight;
    heights[i].italic = italic;
    heights[i].valid = 1;
  }
  return heights[i].value;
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
  live_from = -1;
  return 0;
}

/* Only a captured pan guarantees the paint commands, their order and all
 * resources are unchanged. A regular redraw always starts a new generation. */
static int can_record_pan(const App *app) {
  const LayoutContents content = app->pan->content;
  const int paging = bundle_active()->node[app->pan->index].swipe_threshold > 0;
  int depth = 0;
  for (int i = 0; i < app->npaint; i++) {
    if (depth && (i == content.from.paint || i == content.to.paint)) {
      return 0;
    }
    int kind = app->paint[i].kind;
    depth += (kind == PaintOpacityBegin) - (kind == PaintOpacityEnd);
    depth += app_transform_group(&app->paint[i]) - (kind == PaintTransformEnd);
    if (kind == PaintBackdrop && i >= content.from.paint && i < content.to.paint) {
      return 0;
    }
  }
  for (int i = 0; i < app->nimage; i++) {
    const AppImage *image = &app->image[i];
    if (image->scene3d || (!paging && !image->svg && image->resource < 0)) {
      return 0;
    }
  }
  return 1;
}

void platform_redraw(const App *app) {
  scene = app;
  if (!app->pan || pan_index != app->pan->index) {
    pan_index = app->pan ? app->pan->index : -1;
    pan_generation++;
    pan_eligible = app->pan && can_record_pan(app);
  }
  if (!dispatching_frame) {
    if (pan_eligible) {
      int page = bundle_active()->node[pan_index].swipe_threshold > 0;
      (*jni)->CallVoidMethod(jni, activity, invalidate_pan, (jboolean)page);
    } else {
      (*jni)->CallVoidMethod(jni, activity, invalidate);
    }
  }
}

void platform_close(void) {
  live_from = -1;
  pan_index = -1;
  pan_eligible = 0;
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

JNIEXPORT void JNICALL Java_com_ziran_app_CheckedRuntime_runtimeInitialize(
    JNIEnv *env, jclass host, jobject application, jobject assets, jstring directory,
    jobject window, jobject image) {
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
#ifdef ZIRAN_ANDROID_RUNNER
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
  AAsset *asset = AAssetManager_open(manager, "app.zx", AASSET_MODE_BUFFER);
  if (!asset) {
    zx_error("missing checked app.zx asset");
  }
  off_t length = AAsset_getLength(asset);
  if (length < 8 || length > 64 * 1024 * 1024) {
    zx_error("invalid ZX asset size");
  }
  void *bytes = malloc((size_t)length);
  if (!bytes || AAsset_read(asset, bytes, (size_t)length) != length) {
    zx_error("cannot read ZX asset");
  }
  AAsset_close(asset);
  zx_load(&machine, bytes, (size_t)length);
  free(bytes);
  zx_native_bind(&machine);
#endif
  zx_host_prepare(&machine);
  picture_callback = picture_action = zx_void();
  playback_callback = zx_void();
  picture_enabled = 0;
  picture_action_root = (ZxRoots){machine.roots, &picture_action, 1};
  picture_callback_root = (ZxRoots){&picture_action_root, &picture_callback, 1};
  playback_callback_root = (ZxRoots){&picture_callback_root, &playback_callback, 1};
  machine.roots = &playback_callback_root;
  zx_register_native(&machine, "window.tilt", window_tilt);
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
#ifndef ZIRAN_ANDROID_RUNNER
  zx_initialize(&machine);
#endif
}

#ifdef ZIRAN_ANDROID_RUNNER
// JNI boundaries own the error and the event loop. No sleeping on the UI thread.
static ZxValue run_step(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (n == 2) {
    zx_launch_call(r, args[0], zx_json_parse(r, args[1], 0));
  } else if (n == 1) {
    zx_start(r);
  }
  if (r->program.view < 0 && zx_async_pending(r)) {
    zx_async_step(r, ZX_FRAME_TASK_LIMIT);
  }
  if (r->program.view < 0 && !zx_async_pending(r)) {
    ZxValue result = zx_launch_result(r);
    if (result.type != ZX_VOID && n != 1) {
      return zx_json_stringify(r, result);
    }
  }
  return zx_void();
}

static int runner_call(JNIEnv *env, const ZxValue *args, size_t count,
                       ZxValue *result) {
  ZxValue fn = zx_native_closure(&machine, run_step, NULL, 0);
  if (!zx_protected_call(&machine, fn, args, count, result)) {
    char *message =
        zx_to_utf8(&machine, zx_text(&machine, zx_lua_text(&machine, *result)));
    (*env)->ThrowNew(env, (*env)->FindClass(env, "java/lang/IllegalArgumentException"),
                     message);
    free(message);
    return 0;
  }
  *result = zx_lua_first(*result);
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
  machine.write = NULL;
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

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeStart(JNIEnv *env,
                                                                  jobject self) {
  assert_runtime_owner();
  jni = env;
  activity = (*env)->NewGlobalRef(env, self);
  activity_class = (*env)->NewGlobalRef(env, (*env)->GetObjectClass(env, self));
  measure =
      (*env)->GetMethodID(env, activity_class, "measure", "(Ljava/lang/String;III)I");
  height = (*env)->GetMethodID(env, activity_class, "textHeight", "(III)I");
  sample_tilt = (*env)->GetMethodID(env, activity_class, "sampleTilt", "()I");
  invalidate = (*env)->GetMethodID(env, activity_class, "requestFrame", "()V");
  schedule_wake =
      (*env)->GetMethodID(env, activity_class, "scheduleServiceFrame", "()V");
  invalidate_pan = (*env)->GetMethodID(env, activity_class, "requestPanFrame", "(Z)V");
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
  shadow = (*env)->GetMethodID(env, activity_class, "drawShadow",
                               "(Landroid/graphics/Canvas;IIIIIIIIII)V");
  box = (*env)->GetMethodID(env, activity_class, "drawBox",
                            "(Landroid/graphics/Canvas;IIIIIIII)V");
  gradient_tile = (*env)->GetMethodID(env, activity_class, "drawGradientTile",
                                      "(Landroid/graphics/Canvas;[IIIIIIIIII)V");
  gradient_strip = (*env)->GetMethodID(env, activity_class, "drawGradientStrip",
                                       "(Landroid/graphics/Canvas;[IIIIIZ)V");
  label = (*env)->GetMethodID(env, activity_class, "drawLabel",
                              "(Landroid/graphics/Canvas;Ljava/lang/String;IIIIIIF)V");
  clipped_label = (*env)->GetMethodID(
      env, activity_class, "drawClippedLabel",
      "(Landroid/graphics/Canvas;Ljava/lang/String;IIIIIIIIIIFII)V");
  register_image =
      (*env)->GetMethodID(env, activity_class, "registerImage", "(I[BIZ)Z");
  create_rgba = (*env)->GetMethodID(env, activity_class, "createRgba",
                                    "(IIIIIII)Landroid/graphics/Bitmap;");
  restore_image = (*env)->GetMethodID(env, activity_class, "restoreImage", "(IZ)Z");
  prepare_image = (*env)->GetMethodID(env, activity_class, "prepareImage", "(I[BI)V");
  drop_image = (*env)->GetMethodID(env, activity_class, "dropImage", "(IZ)V");
  draw_image = (*env)->GetMethodID(env, activity_class, "drawImage",
                                   "(Landroid/graphics/Canvas;IIIIIFFIIIIIZ)V");
  draw_gauge = (*env)->GetMethodID(env, activity_class, "drawGauge",
                                   "(Landroid/graphics/Canvas;IIIIFFIIIIFI)V");
  draw_svg = (*env)->GetMethodID(env, activity_class, "drawSvg",
                                 "(Landroid/graphics/Canvas;[F[IIIII)V");
  backdrop = (*env)->GetMethodID(env, activity_class, "drawBackdrop",
                                 "(Landroid/graphics/Canvas;I)V");
  begin_frame = (*env)->GetMethodID(env, activity_class, "beginFrame",
                                    "(Landroid/graphics/Canvas;IZ)V");
  paint_clip = (*env)->GetMethodID(env, activity_class, "paintClip",
                                   "(Landroid/graphics/Canvas;IIIIZIIIIII)V");
  paint_transform = (*env)->GetMethodID(env, activity_class, "paintTransform",
                                        "(Landroid/graphics/Canvas;FFFFFF)V");
  paint_layer = (*env)->GetMethodID(env, activity_class, "paintLayer",
                                    "(Landroid/graphics/Canvas;I)V");
  if (!begin_frame || !paint_clip || !paint_transform || !paint_layer ||
      !gradient_tile || !gradient_strip) {
    return;
  }
  input_modifiers = 0;
  loaded_images =
      calloc(machine.program.resource_count ? machine.program.resource_count : 1, 1);
  if (!loaded_images) {
    zx_error("out of memory");
  }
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
  memset(heights, 0, sizeof heights);
  free(loaded_images);
  loaded_images = NULL;
  page_image_count = 0;
  refresh_page_preloads = 0;
  memset(dynamic_images, 0, sizeof dynamic_images);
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

JNIEXPORT jboolean JNICALL Java_com_ziran_app_CheckedRuntime_runtimeServiceFrame(
    JNIEnv *env, jclass host, jstring id) {
  assert_runtime_owner();
  (void)host;
  jni = env;
  if (!id) {
    return JNI_FALSE;
  }
  const char *name = (*env)->GetStringUTFChars(env, id, NULL);
  if (!name) {
    return JNI_FALSE;
  }
  int pending = zx_app_service_frame(&machine, name);
  (*env)->ReleaseStringUTFChars(env, id, name);
  if (scene) {
    zx_ui_update();
  }
  return pending ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimePause(JNIEnv *env,
                                                                  jobject activity) {
  assert_runtime_owner();
  (void)env;
  (void)activity;
  if (machine.flush_services) {
    machine.flush_services(&machine);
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

JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_runtimePointer(
    JNIEnv *env, jobject self, jint kind, jint x, jint y, jint modifiers, jint tool) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  input_modifiers = (unsigned)modifiers;
  if (kind == 0) {
    return zx_ui_pointer_down(x, y,
                              tool == 1                  ? "touch"
                              : (tool == 2 || tool == 4) ? "pen"
                              : tool == 3                ? "mouse"
                                                         : "")
               ? JNI_TRUE
               : JNI_FALSE;
  }
  if (kind == 1) {
    zx_ui_pointer_move(x, y);
  } else if (kind == 2 || kind == 3) {
    zx_ui_pointer_up(x, y, kind == 3);
  } else if (kind == 4) {
    zx_ui_pointer_leave();
  }
  return JNI_FALSE;
}

/* Frame callbacks can update image handles and paint offsets. Keep
 * every live provider in the repainted interval, extending it to whole groups
 * so neither static display list depends on another canvas's save stack. */
static void find_live_paints(const App *app) {
  int depth = 0, group = 0;
  live_from = app->npaint;
  live_to = 0;
  for (int i = 0; i < app->npaint; i++) {
    const AppPaint *paint = &app->paint[i];
    if (!depth) {
      group = i;
    }
    depth += (paint->kind == PaintOpacityBegin) + app_transform_group(paint);
    depth -= (paint->kind == PaintOpacityEnd) + (paint->kind == PaintTransformEnd);
    if (paint->kind == PaintBackdrop) {
      // A backdrop samples earlier paints on the same canvas.
      live_from = app->npaint;
      return;
    }
    if (paint->kind == PaintImage) {
      const AppImage *image = &app->image[paint->index];
      if (image->load || image->scene3d || image->live_frame) {
        if (group < live_from) {
          live_from = group;
        }
        live_to = i + 1;
      }
    }
    if (!depth && live_to > group) {
      live_to = i + 1;
    }
  }
}

// Only an already laid out live layer may bypass the metadata transfer.
// Input, resize and view rebuilds publish a new scene generation.
enum { RetainedPixels = 3 };

JNIEXPORT jint JNICALL Java_com_ziran_app_ZxActivity_runtimeFrame(JNIEnv *env,
                                                                  jobject self,
                                                                  jdouble time,
                                                                  jint retained) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  wake_pending = 0;
  dispatching_frame = 1;
  int changed = zx_ui_frame(time);
  if (changed == ZX_UI_PIXELS && live_from < 0 && scene && !pan_eligible) {
    find_live_paints(scene);
  }
  dispatching_frame = 0;
  if (changed == ZX_UI_PIXELS && retained && retained == (jint)scene_generation &&
      !pan_eligible && live_from >= 0 && live_from < live_to) {
    return RetainedPixels;
  }
  return changed;
}

JNIEXPORT jint JNICALL Java_com_ziran_app_ZxActivity_runtimeFrameDelay(JNIEnv *env,
                                                                       jobject self,
                                                                       jint unchanged) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  return wake_pending ? 0 : zx_ui_frame_delay(unchanged);
}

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

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeText(
    JNIEnv *env, jobject self, jstring value, jint anchor, jint caret) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_text_selection(from_java(value), (int)anchor, (int)caret);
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

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeScroll(JNIEnv *env,
                                                                   jobject self, jint x,
                                                                   jint y) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_scroll_delta(x, y);
}

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_runtimeViewport(JNIEnv *env,
                                                                     jobject self,
                                                                     jint width,
                                                                     jint height) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  zx_ui_resize(width, height);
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
  for (int i = 0; i < scene->nbutton; i++) {
    const AppButton *button = &scene->button[i];
    if (button->kind != 3) {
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
    jobjectArray result = (*env)->NewObjectArray(
        env, 41, (*env)->FindClass(env, "java/lang/String"), NULL);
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
                                     "%zu,%d,%d,%d,%lu,%u;", units, run->font.size,
                                     run->font.weight, run->font.italic, run->color,
                                     run->decoration);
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
    for (int j = 0; j < 41; j++) {
      char number[32];
      const char *value = j < 4 ? strings[j] : number;
      if (j >= 4 && j < 8) {
        snprintf(number, sizeof number, "%d",
                 j == 4   ? button->x
                 : j == 5 ? button->y
                 : j == 6 ? button->w
                          : button->h);
      }
      if (j >= 15 && j < 18) {
        snprintf(number, sizeof number, "%lu",
                 j == 15   ? scene->editor.color
                 : j == 16 ? scene->editor.bg
                           : (unsigned long)button->size);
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
        snprintf(number, sizeof number, "%lu", scene->editor.selection_bg);
      }
      if (j == 31) {
        snprintf(number, sizeof number, "%lu", scene->editor.selection_color);
      }
      if (j == 32) {
        snprintf(number, sizeof number, "%u", scene->editor.selection_style);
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
        snprintf(number, sizeof number, "%d", scene->editor.align);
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
      }
      jstring s = java_text(value);
      (*env)->SetObjectArrayElement(env, result, j, s);
      (*env)->DeleteLocalRef(env, s);
    }
    free(rich);
    return result;
  }
  return NULL;
}

/* Canvas can record a uniform CSS box directly. Avoid rasterizing and
 * uploading tiles on every frame for solid cards, round buttons and dots. */
static int canvas_box(const AppRect *rect) {
  const CssBorderPaint *css = &rect->css_box;
  if (!css->active || rect->background_gradient) {
    return 0;
  }
  float radius = css->radius[0], width = css->width[0];
  if (radius != floorf(radius) || width != floorf(width) || 2 * width > rect->w ||
      2 * width > rect->h) {
    return 0;
  }
  for (int i = 0; i < 4; i++) {
    if (css->background.clip[i] || css->shape[i] != 1 || css->radius[2 * i] != radius ||
        css->radius[2 * i + 1] != radius || css->width[i] != width ||
        (width && (css->style[i] != CSS_BORDER_SOLID ||
                   css->color[i] != css->color[0] || (css->color[i] >> 24) != 255))) {
      return 0;
    }
  }
  return 1;
}

/* A single straight rule needs a fill and one strip, independent of the
 * size of the container. Leave joins and complex edges to the CSS painter. */
static int canvas_rule(const AppRect *rect) {
  const CssBorderPaint *css = &rect->css_box;
  if (!css->active || rect->background_gradient) {
    return -1;
  }
  int side = -1;
  for (int i = 0; i < 4; i++) {
    if (css->background.clip[i] || css->radius[2 * i] || css->radius[2 * i + 1]) {
      return -1;
    }
    float width = css->width[i];
    if (width) {
      if (side >= 0 || css->style[i] != CSS_BORDER_SOLID ||
          (css->color[i] >> 24) != 255 || width != floorf(width) ||
          width > (i % 2 ? rect->w : rect->h)) {
        return -1;
      }
      side = i;
    }
  }
  return side;
}

// Rectangular, axis-aligned fades are identical along one dimension. Sample
// the original CSS painter down one column or across one row, including its
// alpha composition, and let Canvas replicate it over the clipped rectangle.
static int gradient_strip_axis(const AppRect *rect) {
  const CssGradient *g = rect->background_gradient;
  const CssBorderPaint *css = &rect->css_box;
  if (!g || g->kind || !css->active || (g->direction_x && g->direction_y)) {
    return -1;
  }
  int vertical = g->direction_y != 0;
  // A numeric angle uses sin/cos in the CSS painter. Even multiples of
  // 90 degrees can have a nonzero cross-axis component after rounding.
  if (!vertical && !g->direction_x) {
    return -1;
  }
  for (int i = 0; i < 4; i++) {
    if (css->width[i] || css->radius[2 * i] || css->radius[2 * i + 1] ||
        css->background.clip[i]) {
      return -1;
    }
  }
  const CssBackgroundPaint *bg = &css->background;
  int cross = !vertical;
  if (bg->origin[cross] || bg->offset[cross] ||
      bg->size[cross] != (vertical ? rect->w : rect->h) ||
      bg->area[cross] != bg->size[cross]) {
    return -1;
  }
  return vertical;
}

static int draw_gradient(JNIEnv *env, jobject canvas, const AppRect *rect,
                         AppClip clip) {
  if (rect->w <= 0 || rect->h <= 0) {
    return 1;
  }
  if (canvas_box(rect)) {
    const CssBorderPaint *css = &rect->css_box;
    if (rect->color != STYLE_TRANSPARENT || css->width[0]) {
      (*env)->CallVoidMethod(env, activity, box, canvas, rect->x, rect->y, rect->w,
                             rect->h, (jint)rect->color, (jint)css->radius[0],
                             (jint)css->width[0], (jint)css->color[0]);
    }
    return !(*env)->ExceptionCheck(env);
  }
  int side = canvas_rule(rect);
  if (side >= 0) {
    if (rect->color != STYLE_TRANSPARENT) {
      (*env)->CallVoidMethod(env, activity, box, canvas, rect->x, rect->y, rect->w,
                             rect->h, (jint)rect->color, 0, 0, 0);
      if ((*env)->ExceptionCheck(env)) {
        return 0;
      }
    }
    int width = (int)rect->css_box.width[side];
    int x = rect->x + (side == 1 ? rect->w - width : 0);
    int y = rect->y + (side == 2 ? rect->h - width : 0);
    (*env)->CallVoidMethod(env, activity, box, canvas, x, y, side % 2 ? width : rect->w,
                           side % 2 ? rect->h : width,
                           (jint)(rect->css_box.color[side] & 0xffffff), 0, 0, 0);
    return !(*env)->ExceptionCheck(env);
  }
  CssGradientPaint paint;
  if (!rect->css_box.active &&
      !css_gradient_prepare(rect->background_gradient, rect->w, rect->h, &paint)) {
    return 0;
  }
  int left = rect->x > clip.x ? rect->x : clip.x;
  int top = rect->y > clip.y ? rect->y : clip.y;
  int right = rect->x + rect->w, bottom = rect->y + rect->h;
  if (right > clip.x + clip.w) {
    right = clip.x + clip.w;
  }
  if (bottom > clip.y + clip.h) {
    bottom = clip.y + clip.h;
  }
  if (right <= left || bottom <= top) {
    return 1;
  }
  uint32_t pixels[64 * 64];
  int axis = gradient_strip_axis(rect);
  int samples = axis ? bottom - top : right - left;
  if (axis >= 0 && samples <= 64 * 64) {
    int w = axis ? 1 : samples, h = axis ? samples : 1;
    if (!css_border_raster(rect, left - rect->x, top - rect->y, w, h, pixels, w, 0)) {
      return 0;
    }
    jintArray strip = (*env)->NewIntArray(env, samples);
    if (!strip) {
      return 0;
    }
    (*env)->SetIntArrayRegion(env, strip, 0, samples, (const jint *)pixels);
    if (!(*env)->ExceptionCheck(env)) {
      (*env)->CallVoidMethod(env, activity, gradient_strip, canvas, strip, left, top,
                             right - left, bottom - top, (jboolean)axis);
    }
    (*env)->DeleteLocalRef(env, strip);
    return !(*env)->ExceptionCheck(env);
  }
  jintArray data = (*env)->NewIntArray(env, 64 * 64);
  if (!data) {
    return 0;
  }
  for (int y = top; y < bottom; y += 64) {
    for (int x = left; x < right; x += 64) {
      unsigned w = right - x < 64 ? right - x : 64;
      unsigned h = bottom - y < 64 ? bottom - y : 64;
      if (rect->css_box.active) {
        if (!css_border_raster(rect, x - rect->x, y - rect->y, w, h, pixels, w, 0)) {
          (*env)->DeleteLocalRef(env, data);
          return 0;
        }
      } else {
        css_gradient_raster(&paint, x - rect->x, y - rect->y, w, h, pixels, w, 0);
      }
      (*env)->SetIntArrayRegion(env, data, 0, w * h, (const jint *)pixels);
      if (!(*env)->ExceptionCheck(env)) {
        (*env)->CallVoidMethod(env, activity, gradient_tile, canvas, data, x, y, w, h,
                               rect->x, rect->y, rect->w, rect->h,
                               (jint)(rect->css_box.active ? 0 : rect->radius));
      }
      if ((*env)->ExceptionCheck(env)) {
        (*env)->DeleteLocalRef(env, data);
        return 0;
      }
    }
  }
  (*env)->DeleteLocalRef(env, data);
  return 1;
}

static void draw_shadows(JNIEnv *env, jobject canvas, const BoxShadows *shadows, int x,
                         int y, int w, int h, int radius) {
  for (int i = shadows->count - 1; i >= 0; i--) {
    const BoxShadow *s = &shadows->layers[i];
    (*env)->CallVoidMethod(env, activity, shadow, canvas, x, y, w, h, radius, s->x,
                           s->y, s->blur, s->spread, (jint)s->color);
  }
}

/* Shadows.java fills one bitmap per cache miss through the UI core's shared
   rasterizer: the blurred, spread rounded rectangle with the element's own
   antialiased shape removed, tinted with the shadow color. */
JNIEXPORT jintArray JNICALL Java_com_ziran_app_Shadows_nativePixels(
    JNIEnv *env, jclass type, jint width, jint height, jint radius, jint dx, jint dy,
    jint blur, jint spread, jint color, jintArray bounds) {
  (void)type;
  BoxShadow shadow = {.x = (short)dx,
                      .y = (short)dy,
                      .blur = (short)blur,
                      .spread = (short)spread,
                      .color = (unsigned)color};
  int mw, mh;
  unsigned char *alpha =
      ui_mask_shadow(width, height, radius, &shadow, UI_MASK_SAMPLES_16, &mw, &mh);
  if (!alpha) {
    return NULL;
  }
  jintArray pixels = (*env)->NewIntArray(env, (jsize)mw * (jsize)mh);
  if (!pixels) {
    free(alpha);
    return NULL;
  }
  jint *out = (*env)->GetIntArrayElements(env, pixels, NULL);
  if (!out) {
    (*env)->DeleteLocalRef(env, pixels);
    free(alpha);
    return NULL;
  }
  unsigned rgb = (unsigned)color & 0xffffff;
  unsigned opacity = (unsigned)color >> 24;
  size_t count = (size_t)mw * (size_t)mh;
  for (size_t i = 0; i < count; i++) {
    unsigned coverage = ((unsigned)alpha[i] * opacity + 127) / 255;
    out[i] = (jint)((coverage << 24) | rgb);
  }
  (*env)->ReleaseIntArrayElements(env, pixels, out, 0);
  jint area[3] = {mw, mh, ui_mask_shadow_pad(blur, spread)};
  (*env)->SetIntArrayRegion(env, bounds, 0, 3, area);
  free(alpha);
  return pixels;
}

// Convert eight interleaved pixels at a time on ARM. The high byte of
// (product + 128) plus its own high byte gives exact rounding by 255.
static void premultiply_row(unsigned char *out, const unsigned char *src, unsigned w) {
#ifdef __ARM_NEON
  while (w >= 8) {
    uint8x8x4_t pixel = vld4_u8(src);
    for (int i = 0; i < 3; i++) {
      uint16x8_t product = vmull_u8(pixel.val[i], pixel.val[3]);
      uint16x8_t biased = vaddq_u16(product, vdupq_n_u16(128));
      pixel.val[i] = vaddhn_u16(biased, vshrq_n_u16(biased, 8));
    }
    vst4_u8(out, pixel);
    src += 32;
    out += 32;
    w -= 8;
  }
#endif
  for (unsigned x = 0; x < w; x++, src += 4, out += 4) {
    unsigned alpha = src[3];
    out[0] = (src[0] * alpha + 127) / 255;
    out[1] = (src[1] * alpha + 127) / 255;
    out[2] = (src[2] * alpha + 127) / 255;
    out[3] = alpha;
  }
}

// Preserve logical coordinates while trimming empty pixels before upload.
static int rgba_bounds(const unsigned char *pixels, int w, int h, size_t stride,
                       jint rect[4]) {
  // Full-bleed textures should cost only two alpha reads.
  if (pixels[3] && pixels[(h - 1) * stride + 4 * (w - 1) + 3]) {
    return 0;
  }
  int left = w, right = 0, top = h, bottom = 0;
  for (int y = 0; y < h; y++) {
    const unsigned char *row = pixels + y * stride;
    int x = 0;
    while (x < w && !row[4 * x + 3]) {
      x++;
    }
    if (x == w) {
      continue;
    }
    if (top == h) {
      top = y;
    }
    bottom = y + 1;
    if (x < left) {
      left = x;
    }
    x = w;
    while (x > right && !row[4 * (x - 1) + 3]) {
      x--;
    }
    right = x;
  }
  if (!bottom) {
    return 0;
  }
  // Leave one transparent texel around the artwork for bilinear filtering.
  left -= left > 0;
  top -= top > 0;
  right += right < w;
  bottom += bottom < h;
  // Avoid cropping for small savings.
  if ((right - left) * (bottom - top) > (int64_t)w * h * 7 / 8) {
    return 0;
  }
  rect[0] = left;
  rect[1] = top;
  rect[2] = right - left;
  rect[3] = bottom - top;
  return 1;
}

// Read the decoder's RGBA buffer directly. This runs on the image worker as
// well as on first paint, so it must not touch the UI or the ZX machine.
JNIEXPORT jboolean JNICALL Java_com_ziran_app_ZxActivity_nativePageBounds(
    JNIEnv *env, jclass cls, jobject bitmap, jintArray bounds) {
  AndroidBitmapInfo info;
  void *pixels;
  if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
      info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
      AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) {
    return JNI_FALSE;
  }
  jint rect[4];
  int trimmed = rgba_bounds(pixels, info.width, info.height, info.stride, rect);
  if (AndroidBitmap_unlockPixels(env, bitmap) != ANDROID_BITMAP_RESULT_SUCCESS ||
      !trimmed) {
    return JNI_FALSE;
  }
  (*env)->SetIntArrayRegion(env, bounds, 0, 4, rect);
  return JNI_TRUE;
}

// Providers own straight RGBA until the next render. Fill the Android bitmap
// synchronously, avoiding a Java byte array and a second ARGB staging array.
static int register_rgba(JNIEnv *env, const AppImage *image) {
  if (image->length < 8) {
    return 0;
  }
  const unsigned char *src = image->bytes;
  unsigned w = src[0] | src[1] << 8 | src[2] << 16 | (unsigned)src[3] << 24;
  unsigned h = src[4] | src[5] << 8 | src[6] << 16 | (unsigned)src[7] << 24;
  if (!w || !h || w > 16384 || h > 16384 || w * h > 16777216 ||
      image->length - 8 != (size_t)w * h * 4) {
    return 0;
  }
  src += 8;
  jint rect[4] = {0, 0, (jint)w, (jint)h};
  // Limit synchronous scanning to small live frames. Do this before creating
  // the bitmap so empty margins never reach the allocator or the GPU.
  if (image->resource < 0 && w * h >= 4096 && w * h <= 512 * 512) {
    rgba_bounds(src, w, h, w * 4, rect);
  }
  unsigned width = rect[2], height = rect[3];
  jobject bmp =
      (*env)->CallObjectMethod(env, activity, create_rgba, image->resource, (jint)w,
                               (jint)h, rect[0], rect[1], rect[2], rect[3]);
  if (!bmp) {
    return 0;
  }
  AndroidBitmapInfo info;
  void *pixels;
  int ok = AndroidBitmap_getInfo(env, bmp, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
           info.format == ANDROID_BITMAP_FORMAT_RGBA_8888 && info.width == width &&
           info.height == height && info.stride >= width * 4 &&
           AndroidBitmap_lockPixels(env, bmp, &pixels) == ANDROID_BITMAP_RESULT_SUCCESS;
  if (ok) {
    src += ((size_t)rect[1] * w + rect[0]) * 4;
    for (unsigned y = 0; y < height; y++) {
      unsigned char *row = (unsigned char *)pixels + y * (size_t)info.stride;
      premultiply_row(row, src + (size_t)y * w * 4, width);
    }
    ok = AndroidBitmap_unlockPixels(env, bmp) == ANDROID_BITMAP_RESULT_SUCCESS;
  }
  (*env)->DeleteLocalRef(env, bmp);
  if (!ok && !(*env)->ExceptionCheck(env)) {
    (*env)->CallVoidMethod(env, activity, drop_image, image->resource, JNI_FALSE);
  }
  return ok;
}

static int *image_slot(int resource) {
  int *free_slot = NULL;
  for (size_t i = 0; i < sizeof dynamic_images / sizeof *dynamic_images; i++) {
    if (dynamic_images[i] == resource) {
      return &dynamic_images[i];
    }
    if (!dynamic_images[i]) {
      free_slot = &dynamic_images[i];
    }
  }
  return free_slot;
}

// Keep in sync with ZxActivity.prepareImage.
enum { ImagePage, ImageIcon, ImagePreview };

// The worker only sees a copy of immutable package data. Providers and the
// lifetime of the ZX image stay on the UI thread.
static int queue_image(JNIEnv *env, int id, jint kind) {
  const ZxResource *resource = &machine.program.resources[id];
  jbyteArray bytes = (*env)->NewByteArray(env, (jsize)resource->length);
  if (!bytes) {
    return 0;
  }
  (*env)->SetByteArrayRegion(env, bytes, 0, (jsize)resource->length,
                             (const jbyte *)resource->bytes);
  (*env)->CallVoidMethod(env, activity, prepare_image, id, bytes, kind);
  (*env)->DeleteLocalRef(env, bytes);
  return !(*env)->ExceptionCheck(env);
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

  struct IconBudget {
    unsigned count, pixels;
  } small = {16, 192 * 1024}, sheets = {4, 768 * 1024};

  for (uint32_t id = 0;
       id < machine.program.resource_count && id < 512 && (small.count || sheets.count);
       id++) {
    if (loaded_images[id]) {
      continue;
    }
    const ZxResource *resource = &machine.program.resources[id];
    unsigned pixels;
    if (!strcmp(resource->mime, "image/png")) {
      pixels = png_icon_pixels(resource);
    } else if (!strcmp(resource->mime, "image/webp") && resource->length <= 32 * 1024) {
      pixels = webp_canvas_pixels(resource, 512);
    } else {
      continue;
    }
    struct IconBudget *budget = pixels <= 128 * 128 ? &small : &sheets;
    if (!pixels || !budget->count || pixels > budget->pixels) {
      continue;
    }
    if (!queue_image(env, (int)id, ImageIcon)) {
      return;
    }
    budget->count--;
    budget->pixels -= pixels;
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

// Reclaim previews immediately under pressure. Request fresh hints only on
// the next mount, never on an animation frame of the current carousel.
JNIEXPORT void JNICALL
Java_com_ziran_app_ZxActivity_runtimeTrimPagePreloads(JNIEnv *env, jobject self) {
  assert_runtime_owner();
  (void)env;
  (void)self;
  if (page_image_count) {
    refresh_page_preloads = 1;
  } else {
    zx_ui_request_page_preloads(&page_preloads);
  }
}

// Hints are consumed once, after mounted neighbours have first claim on
// the worker. Do not register a page or keep its resources alive here.
static void prepare_page_preloads(JNIEnv *env) {
  unsigned remaining = 10 * 1024 * 1024, bytes = 2 * 1024 * 1024;
  int count = page_preloads.count;
  page_preloads.count = 0;
  for (int i = 0; i < count; i++) {
    int id = page_preloads.ids[i];
    if ((uint32_t)id >= machine.program.resource_count || loaded_images[id]) {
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
    if (pixels <= 512 * 512 || pixels > remaining) {
      continue;
    }
    if (!queue_image(env, id, ImagePreview)) {
      return;
    }
    remaining -= pixels;
    bytes -= resource->length;
  }
}

// Register only mounted pages. Android may retain their decoded artwork in
// its bounded cache. Dynamic frame providers stay on the UI thread.
static void prepare_pages(JNIEnv *env, int restore_only) {
  for (int i = 0; i < scene->nimage; i++) {
    const AppImage *image = &scene->image[i];
    int id = image->resource;
    if (!app_page_image(image) || (uint32_t)id >= machine.program.resource_count ||
        loaded_images[id]) {
      continue;
    }
    jboolean restored =
        (*env)->CallBooleanMethod(env, activity, restore_image, id, JNI_TRUE);
    if ((*env)->ExceptionCheck(env)) {
      return;
    }
    if (!restored) {
      if (restore_only) {
        continue;
      }
      if (!queue_image(env, id, ImagePage)) {
        return;
      }
    }
    loaded_images[id] = 1;
    page_images[page_image_count++] = id;
  }
}

static int prune_images(JNIEnv *env) {
  // Unmount off-strip pages on every move. Only packaged page images can
  // enter the Android cache, whether switching tabs or leaving the pager.
  int departing[MAX_IMAGE], count = 0;
  for (int slot = 0; slot < page_image_count;) {
    int id = page_images[slot];
    int i = 0;
    while (i < scene->nimage &&
           (scene->image[i].resource != id || !scene->image[i].bytes)) {
      i++;
    }
    if (i < scene->nimage) {
      slot++;
      continue;
    }
    departing[count++] = id;
    loaded_images[id] = 0;
    page_images[slot] = page_images[--page_image_count];
  }
  if (count) {
    // Claim the incoming strip before retiring the old one. Otherwise the
    // outgoing layers can evict the very next page from a full cache.
    // Leave actual decoding of unseen neighbours until after this draw.
    prepare_pages(env, 1);
    if ((*env)->ExceptionCheck(env)) {
      return 0;
    }
    if (refresh_page_preloads && !page_image_count) {
      int i = 0;
      while (i < scene->nimage && !app_page_image(&scene->image[i])) {
        i++;
      }
      if (i == scene->nimage) {
        refresh_page_preloads = 0;
        zx_ui_request_page_preloads(&page_preloads);
      }
    }
    for (int i = 0; i < count; i++) {
      (*env)->CallVoidMethod(env, activity, drop_image, departing[i], JNI_TRUE);
      if ((*env)->ExceptionCheck(env)) {
        return 0;
      }
    }
  }
  for (size_t slot = 0; slot < sizeof dynamic_images / sizeof *dynamic_images; slot++) {
    int id = dynamic_images[slot];
    if (!id) {
      continue;
    }
    int keep = 0;
    for (int i = 0; i < scene->nimage; i++) {
      AppImage image = scene->image[i];
      if (image.resource == id && app_load_image(&image)) {
        keep = 1;
        break;
      }
    }
    if (!keep) {
      (*env)->CallVoidMethod(env, activity, drop_image, id, JNI_FALSE);
      dynamic_images[slot] = 0;
      if ((*env)->ExceptionCheck(env)) {
        return 0;
      }
    }
  }
  return 1;
}

/* Android records a complete hardware display list on each invalidation. Cull
 * by geometry without hashing glyphs, SVG paths, images or the previous frame.
 * Canvas clips unbounded labels, shadows and paired opacity groups itself. */
static int visible_paint(AppPaint command, AppClip view) {
  if (command.kind == PaintOpacityBegin || command.kind == PaintOpacityEnd) {
    return 1;
  }
  if (command.clipped) {
    view = app_clip_intersect(view, command.clip);
    if (view.w <= 0 || view.h <= 0) {
      return 0;
    }
  }
  AppClip box;
  int i = command.index;
  if (command.kind == PaintRect) {
    const AppRect *r = &scene->rect[i];
    if (r->shadows.count) {
      return 1;
    }
    int pad = (r->border + 1) / 2;
    box = (AppClip){r->x - pad, r->y - pad, r->w + pad * 2, r->h + pad * 2};
  } else if (command.kind == PaintButton) {
    const AppButton *b = &scene->button[i];
    if (b->shadows.count) {
      return 1;
    }
    int pad = (b->border + 1) / 2;
    box = (AppClip){b->x - pad, b->y - pad, b->w + pad * 2, b->h + pad * 2};
  } else if (command.kind == PaintImage) {
    const AppImage *image = &scene->image[i];
    box = (AppClip){image->x, image->y, image->w, image->h};
  } else if (command.kind == PaintText && scene->text[i].clip_w > 0) {
    const AppText *t = &scene->text[i];
    box = (AppClip){t->clip_x, t->clip_y, t->clip_w, t->clip_h};
  } else {
    return 1;
  }
  box = app_clip_intersect(view, box);
  return box.w > 0 && box.h > 0;
}

enum {
  FullFrame,
  BeforePan,
  PanContents,
  AfterPan,
  BeforeLive,
  LiveImages,
  AfterLive,
  CaptureFrame
};

static AppClip capture_bounds;

static void paint_scene(JNIEnv *env, jobject canvas, int part, int padding) {
  assert_runtime_owner();
  jni = env;
  int first = part == FullFrame || part == BeforePan || part == BeforeLive;
  if (!scene ||
      (part >= BeforeLive && part != CaptureFrame &&
       (live_from < 0 || live_from >= live_to)) ||
      ((part == LiveImages || part == FullFrame || part == BeforePan) &&
       !prune_images(env))) {
    return;
  }
  (*env)->CallVoidMethod(env, activity, begin_frame, canvas, (jint)scene->bg,
                         (jboolean)first);
  if ((*env)->ExceptionCheck(env)) {
    return;
  }
  /* Device-pixel clipping rounds outward at fractional display densities. */
  AppClip paints = {-1, -1 - padding, scene->w + 2, scene->h + 2 + 2 * padding};
  if (part == CaptureFrame) {
    paints = capture_bounds;
  }
  int from = 0, end = scene->npaint, next_clip = 0;
  const ScrollBox *pan = NULL;
  const Node *node = NULL;
  if (part == CaptureFrame) {
    from = padding;
    end = from + 1;
  } else if (part >= BeforeLive) {
    from = part == BeforeLive ? 0 : part == LiveImages ? live_from : live_to;
    end = part == BeforeLive ? live_from : part == LiveImages ? live_to : scene->npaint;
  } else if (part != FullFrame) {
    node = &bundle_active()->node[pan_index];
    pan = node->scroll;
    if (part == PanContents && node->swipe_threshold) {
      paints = (AppClip){-1 - padding - pan->layout_x, -1, scene->w + 2 + 2 * padding,
                         scene->h + 2};
    }
    if (part != BeforePan) {
      from = part == PanContents ? pan->content.from.paint : pan->content.to.paint;
    }
    if (part != AfterPan) {
      end = part == PanContents ? pan->content.to.paint : pan->content.from.paint;
    }
  }
  int clipped = 0;
  AppClip active = {0};
  int painted_shape = 0, transforms = 0, hidden = 0;
  AppShape shape_active = {0};
  for (int at = from; at < end; at++) {
    AppPaint command = scene->paint[at];
    if (part == CaptureFrame) {
      command.clipped = 0;
      command.shape_count = 0;
    }
    if (part == PanContents) {
      /* The fixed viewport is applied by the compositor. Restore the moving
       * inner clips before culling, including rows just outside the port. */
      command.clipped =
          next_clip < pan->paint_clips && pan->clips[next_clip].index == at;
      if (command.clipped) {
        command.clip = pan->clips[next_clip++].clip;
        command.clip.x += node->x - pan->layout_x;
        command.clip.y += node->y - pan->layout_y;
      }
    }
    if (command.kind == PaintTransformBegin && !app_transform_group(&command)) {
      continue;
    }
    if (hidden || (app_transform_group(&command) &&
                   !app_transform_determinant(command.transform))) {
      /* A singular transform paints no pixels, even for unclipped labels. */
      hidden += app_transform_group(&command) - (command.kind == PaintTransformEnd);
      continue;
    }
    if (part != CaptureFrame && !transforms && !app_transform_group(&command) &&
        !visible_paint(command, paints)) {
      continue;
    }
    if (command.kind == PaintOpacityBegin || command.kind == PaintOpacityEnd ||
        command.kind == PaintTransformEnd) {
      transforms -= command.kind == PaintTransformEnd;
      int alpha = command.kind == PaintOpacityBegin ? (command.index + 128) / 257 : -1;
      (*env)->CallVoidMethod(env, activity, paint_layer, canvas, alpha);
      clipped = painted_shape = 0;
      if ((*env)->ExceptionCheck(env)) {
        return;
      }
      continue;
    }
    if (clipped != command.clipped || painted_shape != command.shape_count ||
        (clipped && memcmp(&active, &command.clip, sizeof active)) ||
        (command.shape_count &&
         memcmp(&shape_active, &command.shape, sizeof shape_active))) {
      (*env)->CallVoidMethod(env, activity, paint_clip, canvas, command.clip.x,
                             command.clip.y, command.clip.w, command.clip.h,
                             (jboolean)command.clipped,
                             (jint)(command.shape_count ? command.shape.kind : 0),
                             (jint)command.shape.radius, command.shape.x,
                             command.shape.y, command.shape.w, command.shape.h);
      clipped = command.clipped;
      active = command.clip;
      painted_shape = command.shape_count;
      shape_active = command.shape;
      if ((*env)->ExceptionCheck(env)) {
        return;
      }
    }
    if (app_transform_group(&command)) {
      const float *m = command.transform;
      (*env)->CallVoidMethod(env, activity, paint_transform, canvas, m[0], m[1], m[2],
                             m[3], m[4], m[5]);
      if ((*env)->ExceptionCheck(env)) {
        return;
      }
      transforms++;
      clipped = painted_shape = 0;
      continue;
    }
    int i = command.index;
    if (command.kind == PaintBackdrop) {
      (*env)->CallVoidMethod(env, activity, backdrop, canvas, i);
    } else if (command.kind == PaintRect) {
      const AppRect *r = &scene->rect[i];
      if (part != CaptureFrame) {
        draw_shadows(env, canvas, &r->shadows, r->x, r->y, r->w, r->h, r->radius);
      }
      /* CSS boxes paint their own fill and border. A gradient's border goes
       * above the image, but its background color still goes underneath. */
      int border = r->background_gradient ? 0 : r->border;
      if (!r->css_box.active && (style_background_alpha(r->color) || border > 0)) {
        (*env)->CallVoidMethod(env, activity, box, canvas, r->x, r->y, r->w, r->h,
                               (jint)r->color, (jint)r->radius, border,
                               (jint)r->border_color);
      }
      if (r->background_gradient || r->css_box.active) {
        /* Inside a transform only the Canvas knows the device clip. */
        AppClip image_clip = transforms ? (AppClip){r->x, r->y, r->w, r->h} : paints;
        if (command.clipped) {
          image_clip = app_clip_intersect(image_clip, command.clip);
        }
        if ((*env)->ExceptionCheck(env) || !draw_gradient(env, canvas, r, image_clip)) {
          return;
        }
        if (!r->css_box.active && r->border) {
          (*env)->CallVoidMethod(env, activity, box, canvas, r->x, r->y, r->w, r->h,
                                 (jint)STYLE_TRANSPARENT, (jint)r->radius,
                                 (jint)r->border, (jint)r->border_color);
        }
      }
    } else if (command.kind == PaintText) {
      const AppText *t = &scene->text[i];
      char *masked = t->password ? text_input_mask(t->text) : NULL;
      jstring local, text = draw_text(masked ? masked : t->text, &local);
      free(masked);
      if (t->clip_w <= 0 && !t->decoration) {
        (*env)->CallVoidMethod(env, activity, label, canvas, text, t->x, t->y, t->size,
                               (jint)t->color, (jint)t->weight, (jint)t->italic,
                               (jdouble)t->letter_spacing);
      } else {
        (*env)->CallVoidMethod(env, activity, clipped_label, canvas, text, t->x, t->y,
                               t->size, (jint)t->color, (jint)t->weight,
                               (jint)t->italic, t->clip_x, t->clip_y, t->clip_w,
                               t->clip_h, (jdouble)t->letter_spacing,
                               (jint)t->decoration, (jint)t->decoration_color);
      }
      if (local) {
        (*env)->DeleteLocalRef(env, local);
      }
    } else if (command.kind == PaintButton) {
      const AppButton *b = &scene->button[i];
      if (part != CaptureFrame) {
        draw_shadows(env, canvas, &b->shadows, b->x, b->y, b->w, b->h, b->radius);
      }
      if (b->css_box.active) {
        AppRect face = {.x = b->x,
                        .y = b->y,
                        .w = b->w,
                        .h = b->h,
                        .color = b->color,
                        .css_box = b->css_box,
                        .background_gradient = b->background_gradient};
        AppClip image_clip = transforms ? (AppClip){b->x, b->y, b->w, b->h} : paints;
        if (command.clipped) {
          image_clip = app_clip_intersect(image_clip, command.clip);
        }
        if (!draw_gradient(env, canvas, &face, image_clip)) {
          return;
        }
      }
      if (!b->css_box.active && (style_background_alpha(b->color) || b->border > 0)) {
        (*env)->CallVoidMethod(env, activity, box, canvas, b->x, b->y, b->w, b->h,
                               (jint)b->color, (jint)b->radius, (jint)b->border,
                               (jint)b->border_color);
      }
      if (!b->label) {
        continue;
      }
      int width = text_font_width(
          (TextFont){b->font, b->size, b->weight, b->italic, b->letter_spacing},
          b->label);
      int h = platform_text_height(b->font, b->size, b->weight, b->italic);
      jstring local, text = draw_text(b->label, &local);
      (*env)->CallVoidMethod(env, activity, label, canvas, text,
                             b->x + (b->w - width) / 2, b->y + (b->h - h) / 2, b->size,
                             (jint)b->foreground, (jint)b->weight, (jint)b->italic,
                             (jdouble)b->letter_spacing);
      if (local) {
        (*env)->DeleteLocalRef(env, local);
      }
    } else if (command.kind == PaintImage) {
      AppImage resolved = scene->image[i];
      const AppImage *image = &resolved;
      if (image->svg) {
        android_svg_draw(env, activity, draw_svg, canvas, image);
        if ((*env)->ExceptionCheck(env)) {
          return;
        }
        continue;
      }
      if (!app_load_image(&resolved)) {
        continue;
      }
      if (image->resource < 0 && !strcmp(image->mime, RADIAL_GAUGE_MIME)) {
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
        (*env)->CallVoidMethod(env, activity, draw_gauge, canvas, image->x, image->y,
                               image->w, image->h, gauge.radius, gauge.progress,
                               gauge.ticks, (jint)gauge.face, (jint)gauge.ink,
                               gauge.value, gauge.text_size, (jint)gauge.text_color);
        if ((*env)->ExceptionCheck(env)) {
          return;
        }
        app_image_result(image, 1);
        continue;
      }
      int dynamic = image->resource < 0;
      if ((!dynamic && (uint32_t)image->resource >= machine.program.resource_count) ||
          image->length > INT_MAX) {
        zx_error("invalid image resource");
      }
      int *slot = dynamic ? image_slot(image->resource) : NULL;
      if (dynamic && !slot) {
        app_image_result(image, 0);
        continue;
      }
      if (dynamic ? *slot != image->resource : !loaded_images[image->resource]) {
        jboolean decoded;
        if (!dynamic &&
            (*env)->CallBooleanMethod(env, activity, restore_image, image->resource,
                                      (jboolean)image->paged)) {
          decoded = JNI_TRUE;
        } else if ((*env)->ExceptionCheck(env)) {
          return;
        } else if (!strcmp(image->mime, "image/x-ziran-rgba")) {
          decoded = register_rgba(env, image);
        } else {
          jbyteArray bytes = (*env)->NewByteArray(env, (jsize)image->length);
          if (!bytes) {
            if (dynamic) {
              (*env)->ExceptionClear(env);
              app_image_result(image, 0);
              continue;
            }
            return;
          }
          (*env)->SetByteArrayRegion(env, bytes, 0, (jsize)image->length,
                                     (const jbyte *)image->bytes);
          decoded = (*env)->CallBooleanMethod(
              env, activity, register_image, (jint)image->resource, bytes,
              (jint)image->decode_edge, (jboolean)(!dynamic && image->paged));
          (*env)->DeleteLocalRef(env, bytes);
        }
        if ((*env)->ExceptionCheck(env)) {
          return;
        }
        if (dynamic) {
          app_image_result(image, decoded);
          *slot = decoded ? image->resource : 0;
          if (!decoded) {
            continue;
          }
        } else {
          loaded_images[image->resource] = 1;
          if (image->paged) {
            page_images[page_image_count++] = image->resource;
          }
        }
      }
      (*env)->CallVoidMethod(env, activity, draw_image, canvas, (jint)image->resource,
                             image->sx, image->sy, image->sw, image->sh,
                             image->x + (image->frame_x - roundf(image->frame_x)),
                             image->y + (image->frame_y - roundf(image->frame_y)),
                             image->w, image->h, image->tinted, (jint)image->tint,
                             image->radius, (jboolean)image->paged);
      if ((*env)->ExceptionCheck(env)) {
        return;
      }
    }
    if ((*env)->ExceptionCheck(env)) {
      return;
    }
  }
  if (part == FullFrame || part == LiveImages) {
    prepare_pages(env, 0);
    if (page_preloads.count && !(*env)->ExceptionCheck(env)) {
      prepare_page_preloads(env);
    }
    zx_safepoint(&machine);
  }
}

typedef struct {
  int x, y, w, h;
} DeviceRect;

typedef struct {
  int font, size, weight, italic, password, decoration, dx, dy, w, h;
  unsigned long color, decoration_color;
  float letter_spacing, sx, sy, phase_x, phase_y;
} TextKey;

typedef struct {
  TextKey key;
  char *text;
  uint64_t hash;
  unsigned char *pixels;
  int width, height, mask, next;
  unsigned stamp;
} TextMask;

enum { TextMaskBuckets = 1024, TextMaskBudget = 16 << 20, GPU_NESTING = 64 };

static struct {
  float sx, sy;
  int *slots;
  unsigned char *moved;
  size_t slot_capacity;
  jmethodID target, canvas;
  TextMask *masks;
  int count, capacity, buckets[TextMaskBuckets];
  size_t bytes;
  unsigned stamp;
} capture;

static DeviceRect device_rect(AppClip b) {
  int x0 = (int)floorf(b.x * capture.sx), y0 = (int)floorf(b.y * capture.sy);
  int x1 = (int)ceilf((b.x + b.w) * capture.sx),
      y1 = (int)ceilf((b.y + b.h) * capture.sy);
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
      capture.moved[slot] = transformed > 0;
    }
  }
  return 1;
}

static int capture_visible(int kind, int index, AppClip *bounds) {
  int slot = capture_slot(kind, index);
  if (capture.moved[slot]) {
    return 1;
  }
  const AppPaint *paint = &scene->paint[capture.slots[slot]];
  AppClip view = {-1, -1, scene->w + 2, scene->h + 2};
  if (paint->clipped) {
    view = app_clip_intersect(view, paint->clip);
  }
  AppClip shown = app_clip_intersect(view, *bounds);
  if (shown.w <= 0 || shown.h <= 0) {
    return 0;
  }
  if (bounds->w > view.w || bounds->h > view.h) {
    *bounds = shown;
  }
  return 1;
}

static jobject capture_raster(int kind, int index, AppClip bounds, DeviceRect d,
                              const unsigned char **pixels, size_t *stride) {
  if (!capture.target) {
    capture.target = (*jni)->GetMethodID(jni, activity_class, "gpuTarget",
                                         "(II)Landroid/graphics/Bitmap;");
    capture.canvas = (*jni)->GetMethodID(jni, activity_class, "gpuCanvas",
                                         "(IIIIFF)Landroid/graphics/Canvas;");
    if (!capture.target || !capture.canvas) {
      return NULL;
    }
  }
  jobject bitmap = (*jni)->CallObjectMethod(jni, activity, capture.target, d.w, d.h);
  if (!bitmap || (*jni)->ExceptionCheck(jni)) {
    return NULL;
  }
  jobject canvas = (*jni)->CallObjectMethod(jni, activity, capture.canvas, d.w, d.h,
                                            d.x, d.y, capture.sx, capture.sy);
  if (canvas && !(*jni)->ExceptionCheck(jni)) {
    capture_bounds = bounds;
    paint_scene(jni, canvas, CaptureFrame, capture.slots[capture_slot(kind, index)]);
  }
  if (canvas) {
    (*jni)->DeleteLocalRef(jni, canvas);
  }
  AndroidBitmapInfo info;
  void *locked = NULL;
  if (!canvas || (*jni)->ExceptionCheck(jni) ||
      AndroidBitmap_getInfo(jni, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
      info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.width < (unsigned)d.w ||
      info.height < (unsigned)d.h ||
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

static int capture_quad(GpuBuilder *b, const GpuPixels *p, DeviceRect d,
                        uint32_t tint) {
  return gpu_builder_texture(b, p, d.x / capture.sx, d.y / capture.sy, d.w / capture.sx,
                             d.h / capture.sy, 0, tint);
}

static int capture_command(GpuBuilder *b, int kind, int index, AppClip bounds) {
  if (bounds.w <= 0 || bounds.h <= 0 || !capture_visible(kind, index, &bounds)) {
    return 1;
  }
  DeviceRect d = device_rect(bounds);
  const unsigned char *pixels;
  size_t stride;
  jobject bitmap = capture_raster(kind, index, bounds, d, &pixels, &stride);
  if (!bitmap) {
    return 0;
  }
  GpuPixels p = {pixels, d.w, d.h, stride, 0};
  int ok = capture_quad(b, &p, d, 0xffffffff);
  capture_release(bitmap);
  return ok;
}

static uint64_t text_hash(const TextKey *key, const char *text) {
  uint64_t h = 14695981039346656037ull;
  const unsigned char *bytes = (const unsigned char *)key;
  for (size_t i = 0; i < sizeof *key; i++) {
    h = (h ^ bytes[i]) * 1099511628211ull;
  }
  for (const unsigned char *c = (const unsigned char *)text; *c; c++) {
    h = (h ^ *c) * 1099511628211ull;
  }
  return h;
}

static void text_masks_link(void) {
  memset(capture.buckets, 0, sizeof capture.buckets);
  for (int i = 0; i < capture.count; i++) {
    int *bucket = &capture.buckets[capture.masks[i].hash % TextMaskBuckets];
    capture.masks[i].next = *bucket;
    *bucket = i + 1;
  }
}

static void text_masks_trim(void) {
  for (unsigned age = 120; capture.bytes > TextMaskBudget; age = 0) {
    int kept = 0;
    for (int i = 0; i < capture.count; i++) {
      TextMask *m = &capture.masks[i];
      if (capture.stamp - m->stamp > age) {
        capture.bytes -= (size_t)m->width * m->height * (m->mask ? 1 : 4);
        free(m->pixels);
        free(m->text);
      } else if (kept++ != i) {
        memcpy(&capture.masks[kept - 1], m, sizeof *m);
      }
    }
    capture.count = kept;
    if (!age) {
      break;
    }
  }
  text_masks_link();
}

static void text_masks_clear(void) {
  for (int i = 0; i < capture.count; i++) {
    free(capture.masks[i].pixels);
    free(capture.masks[i].text);
  }
  free(capture.masks);
  free(capture.slots);
  free(capture.moved);
  memset(&capture, 0, sizeof capture);
}

static unsigned char *text_pixels(const unsigned char *pixels, size_t stride, int w,
                                  int h, unsigned long color, int *mask) {
  unsigned char *out = malloc((size_t)w * h);
  if (!out) {
    return NULL;
  }
  int rgb[3] = {(int)(color >> 16) & 255, (int)(color >> 8) & 255, (int)color & 255};
  *mask = 1;
  for (int y = 0; y < h && *mask; y++) {
    const unsigned char *row = pixels + (size_t)y * stride;
    for (int x = 0; x < w; x++) {
      const unsigned char *px = row + x * 4;
      for (int c = 0; c < 3; c++) {
        int expected = (rgb[c] * px[3] + 127) / 255;
        if (abs(px[c] - expected) > 1) {
          *mask = 0;
          break;
        }
      }
      if (!*mask) {
        break;
      }
      out[(size_t)y * w + x] = px[3];
    }
  }
  if (*mask) {
    return out;
  }
  free(out);
  out = malloc((size_t)w * h * 4);
  for (int y = 0; out && y < h; y++) {
    memcpy(out + (size_t)y * w * 4, pixels + (size_t)y * stride, (size_t)w * 4);
  }
  return out;
}

static const TextMask *text_mask(const AppText *t, AppClip bounds, DeviceRect d) {
  TextKey key;
  memset(&key, 0, sizeof key);
  key.font = t->font;
  key.size = t->size;
  key.weight = t->weight;
  key.italic = t->italic;
  key.password = t->password;
  key.decoration = t->decoration;
  key.dx = t->x - bounds.x;
  key.dy = t->y - bounds.y;
  key.w = bounds.w;
  key.h = bounds.h;
  key.color = t->color;
  key.decoration_color = t->decoration ? t->decoration_color : 0;
  key.letter_spacing = t->letter_spacing;
  key.sx = capture.sx;
  key.sy = capture.sy;
  key.phase_x = bounds.x * capture.sx - d.x;
  key.phase_y = bounds.y * capture.sy - d.y;
  uint64_t hash = text_hash(&key, t->text);
  for (int i = capture.buckets[hash % TextMaskBuckets]; i;
       i = capture.masks[i - 1].next) {
    TextMask *m = &capture.masks[i - 1];
    if (m->hash == hash && !memcmp(&m->key, &key, sizeof key) &&
        !strcmp(m->text, t->text)) {
      m->stamp = capture.stamp;
      return m;
    }
  }
  const unsigned char *pixels;
  size_t stride;
  jobject bitmap =
      capture_raster(PaintText, (int)(t - scene->text), bounds, d, &pixels, &stride);
  if (!bitmap) {
    return NULL;
  }
  int mask = 0;
  unsigned char *owned = text_pixels(pixels, stride, d.w, d.h, t->color, &mask);
  capture_release(bitmap);
  char *text = strdup(t->text);
  if (capture.count == capture.capacity) {
    int capacity = capture.capacity ? capture.capacity * 2 : 256;
    TextMask *masks = realloc(capture.masks, (size_t)capacity * sizeof *masks);
    if (masks) {
      capture.masks = masks;
      capture.capacity = capacity;
    }
  }
  if (!owned || !text || capture.count == capture.capacity) {
    free(owned);
    free(text);
    return NULL;
  }
  int i = capture.count++;
  int *bucket = &capture.buckets[hash % TextMaskBuckets];
  TextMask *m = &capture.masks[i];
  memcpy(&m->key, &key, sizeof key);
  m->text = text;
  m->hash = hash;
  m->pixels = owned;
  m->width = d.w;
  m->height = d.h;
  m->mask = mask;
  m->next = *bucket;
  m->stamp = capture.stamp;
  *bucket = i + 1;
  capture.bytes += (size_t)d.w * d.h * (mask ? 1 : 4);
  return m;
}

static int capture_text(void *user, GpuBuilder *b, const AppText *t) {
  (void)user;
  int pad = t->size + 2;
  TextFont font = {t->font, t->size, t->weight, t->italic, t->letter_spacing};
  int w = text_font_width(font, t->text);
  int h = platform_text_height(t->font, t->size, t->weight, t->italic);
  AppClip bounds = t->clip_w > 0
                       ? (AppClip){t->clip_x, t->clip_y, t->clip_w, t->clip_h}
                       : (AppClip){t->x - pad, t->y - pad, w + 2 * pad, h + 2 * pad};
  if (bounds.w <= 0 || bounds.h <= 0 || !t->text[0] ||
      !capture_visible(PaintText, (int)(t - scene->text), &bounds)) {
    return 1;
  }
  DeviceRect d = device_rect(bounds);
  const TextMask *m = text_mask(t, bounds, d);
  if (!m) {
    return 0;
  }
  GpuPixels p = {m->pixels, m->width, m->height, (size_t)m->width * (m->mask ? 1 : 4),
                 m->mask};
  uint32_t tint = m->mask ? ((uint32_t)(t->color & 0xffffff) << 8) | 255 : 0xffffffff;
  return capture_quad(b, &p, d, tint);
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
  int pad = (r->border + 1) / 2 + 1;
  return capture_command(
      b, PaintButton, (int)(r - scene->button),
      (AppClip){r->x - pad, r->y - pad, r->w + 2 * pad, r->h + 2 * pad});
}

static int capture_image(void *user, GpuBuilder *b, const AppImage *r) {
  (void)user;
  return capture_command(b, PaintImage, (int)(r - scene->image),
                         (AppClip){r->x, r->y, r->w, r->h});
}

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

JNIEXPORT void JNICALL Java_com_ziran_app_ZxActivity_nativeGpuSurface(JNIEnv *env,
                                                                      jobject self,
                                                                      jobject surface) {
  (void)self;
  android_gpu_surface(env, surface);
}

JNIEXPORT jint JNICALL Java_com_ziran_app_ZxActivity_nativeGpuCapture(JNIEnv *env,
                                                                      jobject self,
                                                                      jint width,
                                                                      jint height) {
  assert_runtime_owner();
  (void)self;
  jni = env;
  if (!scene || width <= 0 || height <= 0 || !prune_images(env) || !index_paints()) {
    return -1;
  }
  capture.sx = (float)width / scene->w;
  capture.sy = (float)height / scene->h;
  capture.stamp++;
  GpuCapture provider = {.text = capture_text,
                         .image = capture_image,
                         .box = capture_box,
                         .button = capture_button,
                         .editor = capture_editor,
                         .retain_three = capture_three,
                         .release_three = release_three};
  char error[256];
  GpuScene *frame = gpu_scene_capture(scene, &provider, error, sizeof error);
  if (capture.bytes > TextMaskBudget) {
    text_masks_trim();
  }
  if (!frame) {
    if (!(*env)->ExceptionCheck(env)) {
      zx_error("%s", error);
    }
    return -1;
  }
  android_gpu_submit(frame);
  prepare_pages(env, 0);
  if (page_preloads.count && !(*env)->ExceptionCheck(env)) {
    prepare_page_preloads(env);
  }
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
  char bounds[96], parent[24], children[BUNDLE_MAX_KIDS * 12 + 1], flags[24];
  size_t at = 0;
  children[0] = 0;
  for (int i = 0; i < node->nkids; i++) {
    at += (size_t)snprintf(children + at, sizeof children - at, "%s%d", i ? "," : "",
                           node->kids[i]);
  }
  snprintf(bounds, sizeof bounds, "%d,%d,%d,%d", node->x, node->y, node->w, node->h);
  snprintf(parent, sizeof parent, "%d", node->parent);
  snprintf(flags, sizeof flags, "%u", node->flags);
  char min[32] = "", max[32] = "", now[32] = "";
  if (node->flags & A11Y_RANGE) {
    snprintf(min, sizeof min, "%.17g", node->range_min);
    snprintf(max, sizeof max, "%.17g", node->range_max);
    snprintf(now, sizeof now, "%.17g", node->range_value);
  }
  const char *values[] = {node->name,    node->role, node->value, node->placeholder,
                          children,      flags,      bounds,      parent,
                          node->id_attr, min,        max,         now,
                          node->haspopup};
  jobjectArray result =
      (*env)->NewObjectArray(env, 13, (*env)->FindClass(env, "java/lang/String"), NULL);
  for (int i = 0; i < 13; i++) {
    jstring value = java_text(values[i] ? values[i] : "");
    (*env)->SetObjectArrayElement(env, result, i, value);
    (*env)->DeleteLocalRef(env, value);
  }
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
  if (!node || !(node->flags & A11Y_RANGE) || !node->role ||
      strcmp(node->role, "slider") || !node->id_attr) {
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
  if (!node || (node->flags & A11Y_DISABLED)) {
    return JNI_FALSE;
  }
  if (action == 16 && (node->flags & (A11Y_CLICKABLE | A11Y_FOCUSABLE))) {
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
