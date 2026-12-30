/* Web features that are written in JavaScript, in src/ui/html/library. The build
 * compiles them with Ziran and puts their images here. A window runs one when its page
 * first asks for one of the names that the script returns. A name with _ at its start
 * is for this engine only. */
#include "web-library.inc"

#include "dom_picture.h"
#include "dom_transform.h"
#include <glob.h>

static void timing_add(ZxRuntime *, Node *, ZxValue);
static ZxValue open_media_codec(ZxRuntime *, const ZxValue *);
static ZxValue run_media_codec(ZxRuntime *, const ZxValue *);
static ZxValue source_pixels(ZxRuntime *, const ZxValue *);

/* Keeps the screen on for a page, or stops that. X11 does it for as long as the
 * connection is open. Without a display there is no screen to keep on. */
static void keep_awake(int on) {
#if defined(__linux__) && !defined(__ANDROID__)
  static void *display;
  static int pages;
  pages += on ? 1 : -1;
  void *x11 = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
  void *saver = dlopen("libXss.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!x11 || !saver) {
    return;
  }
  void *(*open_display)(const char *) =
      (void *(*)(const char *))dlsym(x11, "XOpenDisplay");
  int (*close_display)(void *) = (int (*)(void *))dlsym(x11, "XCloseDisplay");
  int (*flush)(void *) = (int (*)(void *))dlsym(x11, "XFlush");
  void (*suspend)(void *, int) =
      (void (*)(void *, int))dlsym(saver, "XScreenSaverSuspend");
  if (pages && !display && (display = open_display(NULL))) {
    suspend(display, 1);
    flush(display);
  } else if (!pages && display) {
    close_display(display);
    display = NULL;
  }
#else
  (void)on;
#endif
}

/* The kinds of media device that this computer has, in the order of the standard. */
static ZxValue media_kinds(ZxRuntime *r) {
  static const struct {
    const char *name, *pattern;
  } kinds[] = {{"audioinput", "/dev/snd/pcmC*D*c"},
               {"videoinput", "/dev/video*"},
               {"audiooutput", "/dev/snd/pcmC*D*p"}};

  ZxValue out = zx_array(r, NULL, 0);
  for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++) {
    glob_t found;
    if (!glob(kinds[i].pattern, GLOB_NOSORT, NULL, &found)) {
      push(r, out, zx_utf8(r, kinds[i].name));
      globfree(&found);
    }
  }
  return out;
}

static ZxValue library_value(ZxRuntime *, Node *, const char *);

/* What a canvas track shows, or null if that is what it showed the last time. */
static ZxValue recorded_frame(ZxRuntime *r, ZxValue data, int always) {
  ZxValue before = field(r, data, "recorded"), frame = canvas_frame(r, data);
  Canvas *old = zx_userdata_data(before, &canvas_class),
         *new = zx_userdata_data(frame, &canvas_class);
  if (!new) {
    return zx_null();
  }
  if (!always && old && old->width == new->width && old->height == new->height) {
    size_t size =
        (size_t)raster.image_surface_get_stride(new->surface) * (size_t)new->height;
    raster.surface_flush(new->surface);
    if (!memcmp(raster.image_surface_get_data(old->surface),
                raster.image_surface_get_data(new->surface), size)) {
      return zx_null();
    }
  }
  put(r, data, "recorded", frame);
  return frame;
}

/* [where the next call goes on, the sound for two speakers that came in since PLACE] */
static ZxValue recorded_sound(ZxRuntime *r, ZxValue data, double place, double rate) {
  AudioRing *ring = zx_userdata_data(field(r, data, "source"), &audio_ring_class);
  size_t size = ring ? (size_t)rate : 0, n = 0;
  float *out = malloc((size + 1) * 2 * sizeof *out);
  if (!out) {
    zx_error("out of memory");
  }
  int on = zx_truth(field(r, data, "enabled"));
  while (n < size && audio_ring_read(ring, &place, rate, out + 2 * n)) {
    if (!on) {
      out[2 * n] = out[2 * n + 1] = 0;
    }
    n++;
  }
  ZxValue pair[] = {zx_number(place),
                    zx_numeric_array(r, ZX_TA_F32, out, n * 2 * sizeof *out)};
  free(out);
  return zx_array(r, pair, 2);
}

/* What the scripts ask from the engine. The first argument says what. */
static ZxValue library_host(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  Node *page = unwrap(fn.heap->items[0]);
  char action[32];
  member_name(args[0], action);
  if (!strcmp(action, "task")) {
    return queue_task(r, args[1], zx_array(r, NULL, 0), 0, 0, 0);
  }
  if (!strcmp(action, "states")) { /* The windows know the objects of each other. */
    ZxValue *shared = &host_state(r).heap->items[HOST_LIBRARY_STATES];
    if (shared->type == ZX_VOID) {
      *shared = args[1];
    }
    return *shared;
  }
  if (!strcmp(action, "class")) { /* A language class of the page's own window. */
    return zx_get(r, page->window.heap->items[0].heap->items[1], args[1]);
  }
  if (!strcmp(action, "policy")) {
    char feature[64];
    member_name(args[1], feature);
    return zx_boolean(policy_enabled(r, page, feature, NULL));
  }
  if (!strcmp(action, "keep awake")) {
    keep_awake(zx_truth(args[1]));
    return zx_void();
  }
  if (!strcmp(action, "media kinds")) {
    return media_kinds(r);
  }
  if (!strcmp(action, "codec")) {
    return open_media_codec(r, args + 1);
  }
  if (!strcmp(action, "frame")) {
    return run_media_codec(r, args + 1);
  }
  if (!strcmp(action, "picture")) {
    return read_picture(r, args + 1, count - 1);
  }
  if (!strcmp(action, "compose")) {
    return compose_picture(r, args + 1);
  }
  if (!strcmp(action, "opaque pixels")) {
    return opaque_pixels(r, args[1]);
  }
  if (!strcmp(action, "media")) {
    return media_field(r, args + 1, count - 1);
  }
  if (!strcmp(action, "media go")) {
    media_resume(r, unwrap(args[1]));
    return zx_void();
  }
  if (!strcmp(action, "media unlock")) {
    Node *node = unwrap(args[1]);
    ZxValue pair[] = {args[1], field(r, node->media, "player")};
    zx_call(r, media_library(r, node, "unlock"), pair, 2);
    return zx_void();
  }
  if (!strcmp(action, "library")) { /* What another script has for the engine. */
    char name[64];
    member_name(args[1], name);
    return library_value(r, page, name);
  }
  if (!strcmp(action, "decrypt")) {
    return decrypt_media(r, args + 1);
  }
  if (!strcmp(action, "media fail")) {
    Node *node = unwrap(args[1]);
    disconnect_capture(r, node);
    media_error(r, node, (int)args[2].number, "The media source has failed.");
    queue_event(r, node->self, new_event(r, "Event", "error"));
    return zx_void();
  }
  if (!strcmp(action, "track frame")) {
    return recorded_frame(r, track_data(r, args[1]), zx_truth(args[2]));
  }
  if (!strcmp(action, "track sound")) {
    return recorded_sound(r, track_data(r, args[1]), args[2].number, args[3].number);
  }
  if (!strcmp(action, "time ranges")) {
    return time_ranges(r, args[1]);
  }
  if (!strcmp(action, "pixels")) {
    return source_pixels(r, args + 1);
  }
  if (!strcmp(action, "layout")) { /* Calls the function when the layout may differ. */
    ZxValue *watch = &host_state(r).heap->items[HOST_LAYOUT], self = page->self;
    if (watch->type != ZX_ARRAY) {
      ZxValue due = zx_void();
      *watch = zx_array(r, &due, 1);
    }
    size_t i = 1;
    while (i < watch->heap->length &&
           watch->heap->items[i].heap->items[0].heap != self.heap) {
      i++;
    }
    if (i == watch->heap->length) {
      ZxValue pair[] = {self, args[1]};
      push(r, *watch, zx_array(r, pair, 2));
    }
    layout_touched(r);
    return zx_void();
  }
  if (!strcmp(action, "timing")) {
    timing_add(r, page, args[1]);
    return zx_void();
  }
  if (!strcmp(action, "transform")) {
    return transform_text(r, args + 1);
  }
  if (!strcmp(action, "event counts")) {
    return event_counts(r, page);
  }
  if (!strcmp(action, "cookies")) {
    ZxValue jar = cookie_jar(r, page);
    return zx_array(r, jar.heap->items, jar.heap->length);
  }
  if (!strcmp(action, "keep cookie")) { /* name, value, path, expires, sameSite, … */
    ZxValue record[] = {args[1],       args[2], args[3], args[4],
                        zx_boolean(1), args[5], args[6]};
    keep_cookie(r, page, cookie_jar(r, page), record);
    return zx_void();
  }
  if (!strcmp(action, "watch cookies")) {
    put(r, page->self, "[[cookies]]", args[1]);
    return zx_void();
  }
  if (!strcmp(action, "opaque")) { /* Whether the page may not keep data. */
    return zx_boolean(page->opaque_origin);
  }
  if (!strcmp(action, "dispatch")) {
    event_state(r, args[2]).heap->items[EVENT_TRUSTED] = zx_boolean(1);
    return zx_boolean(dispatch_along(r, args[1], args[2], args[3]));
  }
  return !strcmp(action, "compressor") ? new_compressor(r, args + 1)
                                       : run_compressor(r, args + 1);
}

/* The names that scripts gave to the engine for DOC, or void. */
static ZxValue library_values(ZxRuntime *r, Node *doc) {
  return field(r, doc->self, "[[libraries]]");
}

static int library_runs(ZxRuntime *r, Node *doc) {
  return library_values(r, doc).type != ZX_VOID;
}

/* Runs the script that returns NAME. FIELDS and FLAGS are those of the window. */
static int run_library(ZxRuntime *r, Node *doc, ZxValue fields, ZxValue flags,
                       const char *name) {
  size_t i = 0, count = sizeof web_libraries / sizeof *web_libraries;
  while (i < count && !token_in(web_libraries[i].names, name)) {
    i++;
  }
  if (i == count) {
    return 0;
  }
  ZxRuntime image = {0};
  char message[256];
  if (!zx_protected_load(&image, web_libraries[i].image, web_libraries[i].size, message,
                         sizeof message)) {
    zx_dispose(&image);
    zx_error(message);
  }
  ZxValue live[] = {zx_void(), library_values(r, doc)}, *result = &live[0];
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  if (!run_entry(r, doc->self, append_script(r, &image), result)) {
    zx_throw(r, *result);
  }
  if (live[1].type == ZX_VOID) {
    live[1] = own_fields(r);
    put(r, doc->self, "[[libraries]]", live[1]);
  }
  ZxValue host = zx_utf8(r, "_host");
  for (size_t k = 0; k < result->heap->length; k++) {
    ZxValue key = result->heap->keys[k], value = result->heap->items[k];
    if (zx_same_value(key, host)) {
      ZxValue calls = zx_native_closure(r, library_host, &doc->self, 1);
      zx_call(r, value, &calls, 1);
    } else if (key.heap->text[0] == '_') {
      zx_set(r, live[1], key, value);
    } else if (!zx_has(r, fields, key)) {
      /* The page can have replaced a class before it asks for another one. */
      int fixed = islower((unsigned char)key.heap->text[0]) &&
                  value.type != ZX_FUNCTION &&
                  !zx_same_value(key, zx_utf8(r, "scheduler"));
      zx_set(r, flags, key,
             zx_number(fixed ? PROPERTY_CONFIG : PROPERTY_WRITE | PROPERTY_CONFIG));
      zx_set(r, fields, key, value);
    }
  }
  r->roots = roots.parent;
  return 1;
}

static ZxValue library_value(ZxRuntime *r, Node *doc, const char *name) {
  ZxValue key = zx_utf8(r, name);
  if (!library_runs(r, doc) || !zx_has(r, library_values(r, doc), key)) {
    ZxValue *window = doc->window.heap->items[0].heap->items;
    run_library(r, doc, window[1], window[2], name);
  }
  return zx_get(r, library_values(r, doc), key);
}
