#include "gpu.h"
#include "gpu_capture.h"
#include "../gpu/pictures.h"
#include "ui.h"
#include "../../ui/damage.h"
#include "../../ui/text_layout.h"
#include "../../zx/ui/internal.h"
#include <emscripten.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

double web_measure(const char *, double, const char *);
/* Writes how far a font goes above and below the baseline, and its line height. */
void web_font_metrics(const char *, float *);
void web_present_window(const char *, int, const char *);
void web_open_url(const char *);
void web_clipboard_write(const char *);
void web_clipboard_read(void);
char *web_dropped(void);
void web_wake(void);
void web_frame_end(void);
void *web_scene3d_capture(const AppImage *) __attribute__((weak));
void web_scene3d_release(void *) __attribute__((weak));
int web_scene3d_draw(void *, void *, unsigned, int, int) __attribute__((weak));
int web_scene3d_samples(void *, void *, unsigned, int, int) __attribute__((weak));
void web_scene3d_captured(void) __attribute__((weak));
void web_scene3d_lost(void) __attribute__((weak));
void web_scene3d_close(void) __attribute__((weak));

enum { FONT_STACKS = 64, FAMILY_LENGTH = 8 * 70, HEIGHTS = 64, WIDTHS = 1024 };

typedef struct {
  int font, weight, italic;
  float size;
} FontKey;

static unsigned font_hash(FontKey key) {
  unsigned bits;
  memcpy(&bits, &key.size, sizeof bits);
  return ((bits ^ (bits >> 16) ^ (bits >> 21)) * 31u + key.font) * 31u +
         key.weight * 7u + key.italic;
}

static int same_font(FontKey a, FontKey b) {
  return a.font == b.font && a.size == b.size && a.weight == b.weight &&
         a.italic == b.italic;
}

typedef struct {
  FontKey key;
  float spacing;
  int width;
  char text[96];
} Width;

typedef struct {
  FontKey key;
  int height;
  PlatformFontMetrics metrics;
} Height;

static struct {
  WebGpu *gpu;
  WebGpuCapture text;
  GpuCapture capture;
  UiDamage damage;
  char *selector;
  double density;
  int exposed, cursor, images_pending, measure_pending;
  unsigned modifiers;
  char *typed, *clipboard, *title;
  int nfontstacks;
  int fontstack_len[FONT_STACKS];
  char fontstacks[FONT_STACKS][8][64];
  char families[FONT_STACKS][FAMILY_LENGTH];
  Height heights[HEIGHTS];
  Width widths[WIDTHS];
  char error[512];
} web = {.density = 1, .cursor = -1};

static const char *const generic[] = {
    "serif",     "sans-serif", "monospace",     "cursive",      "fantasy",
    "system-ui", "ui-serif",   "ui-sans-serif", "ui-monospace", "ui-rounded",
    "emoji",     "math",       "fangsong"};

static void append_family(char *out, const char *name) {
  size_t used = strlen(out);
  int keyword = 0;
  for (size_t i = 0; i < sizeof generic / sizeof *generic; i++) {
    keyword |= !strcmp(name, generic[i]);
  }
  if (used + strlen(name) + 6 >= FAMILY_LENGTH) {
    return;
  }
  if (used) {
    strcat(out, ", ");
    used += 2;
  }
  if (keyword) {
    strcat(out, name);
    return;
  }
  out[used++] = '"';
  for (const char *p = name; *p && used + 3 < FAMILY_LENGTH; p++) {
    if (*p == '"' || *p == '\\') {
      out[used++] = '\\';
    }
    out[used++] = *p;
  }
  out[used++] = '"';
  out[used] = 0;
}

static int fonts_changed(const App *a) {
  if (web.nfontstacks != a->nfontstacks) {
    return 1;
  }
  for (int i = 0; i < a->nfontstacks; i++) {
    if (web.fontstack_len[i] != a->fontstack_len[i] ||
        memcmp(web.fontstacks[i], a->fontstacks[i],
               (size_t)a->fontstack_len[i] * sizeof *a->fontstacks[i])) {
      return 1;
    }
  }
  return 0;
}

void platform_use_fonts(const App *a) {
  if (!fonts_changed(a)) {
    return;
  }
  int count = a->nfontstacks < FONT_STACKS ? a->nfontstacks : FONT_STACKS;
  web.nfontstacks = count;
  for (int i = 0; i < count; i++) {
    web.fontstack_len[i] = a->fontstack_len[i];
    memcpy(web.fontstacks[i], a->fontstacks[i],
           (size_t)a->fontstack_len[i] * sizeof *a->fontstacks[i]);
    web.families[i][0] = 0;
    for (int j = 0; j < a->fontstack_len[i] && j < 8; j++) {
      append_family(web.families[i], a->fontstacks[i][j]);
    }
  }
  memset(web.heights, 0, sizeof web.heights);
  memset(web.widths, 0, sizeof web.widths);
  text_layout_clear_cache();
}

static const char *family(void *user, int font) {
  (void)user;
  return font > 0 && font < web.nfontstacks && web.families[font][0]
             ? web.families[font]
             : "sans-serif";
}

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *s) {
  // Layout repeatedly measures the same words and prefixes. Bound both the
  // table and the scan, and compare the full key even on a hash collision.
  FontKey key = {font, weight, italic, size};
  unsigned hash = font_hash(key);
  size_t n = 0;
  while (n < sizeof web.widths[0].text && s[n]) {
    hash = (hash ^ (unsigned char)s[n++]) * 16777619u;
  }
  Width *entry = &web.widths[hash % WIDTHS];
  int cacheable = n && n < sizeof entry->text;
  if (cacheable && same_font(entry->key, key) && entry->spacing == spacing &&
      !strcmp(entry->text, s)) {
    return entry->width;
  }
  char css[FAMILY_LENGTH + 32];
  web_gpu_font(css, sizeof css, family(NULL, font), size, weight, italic);
  int width = (int)llround(web_measure(css, spacing, s));
  if (cacheable) {
    entry->key = key;
    entry->spacing = spacing;
    entry->width = width;
    memcpy(entry->text, s, n + 1);
  }
  return width;
}

static const Height *font_height(int font, float size, int weight, int italic) {
  FontKey key = {font, weight, italic, size};
  Height *h = &web.heights[font_hash(key) % HEIGHTS];
  if (!h->height || !same_font(h->key, key)) {
    char css[FAMILY_LENGTH + 32];
    web_gpu_font(css, sizeof css, family(NULL, font), size, weight, italic);
    h->key = key;
    float measured[3];
    web_font_metrics(css, measured);
    int ascent = (int)lroundf(measured[0]), descent = (int)lroundf(measured[1]);
    int gap = (int)lroundf(measured[2]) - ascent - descent;
    h->height = (int)ceilf(measured[0] + measured[1]);
    h->metrics = (PlatformFontMetrics){ascent, ascent, descent, gap > 0 ? gap : 0};
  }
  return h;
}

int platform_text_height(int font, float size, int weight, int italic) {
  return font_height(font, size, weight, italic)->height;
}

PlatformFontMetrics platform_font_metrics(int font, float size, int weight,
                                          int italic) {
  return font_height(font, size, weight, italic)->metrics;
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

void platform_raise_window(void) {
}

void platform_open_url(const char *url) {
  web_open_url(url);
}

int platform_window_visible(int visible) {
  (void)visible;
  return 0;
}

void platform_poll_with(int descriptor) {
  (void)descriptor;
}

int platform_key_pending(void) {
  return 0;
}

double platform_event_time(void) {
  return 0;
}

int platform_wake(int descriptor, int on) {
  (void)descriptor;
  (void)on;
  return -1;
}

static void *retain_three(void *user, const AppImage *image) {
  (void)user;
  return web_scene3d_capture ? web_scene3d_capture(image) : NULL;
}

static void release_three(void *user, void *frame) {
  (void)user;
  if (web_scene3d_release) {
    web_scene3d_release(frame);
  }
}

/* A picture the browser has decoded can be drawn now. */
void web_images_changed(void) {
  web.damage.valid = 0;
  web.images_pending = 1;
  web_wake();
}

static void images_changed(void *user, int measured) {
  (void)user;
  web.measure_pending |= measured;
  web_images_changed();
}

static void context_changed(int there) {
  if (there) {
    web.exposed = 1;
    web_images_changed();
  } else if (web_scene3d_lost) {
    web_scene3d_lost();
  }
}

int platform_open(const App *a) {
  char error[256];
  app_theme_text = web_gpu_control_text;
  web.text = (WebGpuCapture){
      .family = family, .changed = images_changed, .scale = (float)web.density};
  web_gpu_images_open(&web.text);
  web.capture = (GpuCapture){.user = &web.text,
                             .text = web_gpu_capture_text,
                             .image = web_gpu_capture_image,
                             .box = web_gpu_capture_box,
                             .button = web_gpu_capture_button,
                             .editor = web_gpu_capture_editor,
                             .retain_three = retain_three,
                             .release_three = release_three,
                             .scale = (float)web.density};
  GpuRenderHost host = {.three = web_scene3d_draw,
                        .three_samples = web_scene3d_samples};
  web.gpu = web_gpu_open(web.selector, &host, context_changed, error, sizeof error);
  if (!web.gpu) {
    zx_error("%s", error);
  }
  web.exposed = 1;
  return platform_apply(a) >= 0;
}

int platform_apply(const App *a) {
  const char *title =
      a->title && (!web.title || strcmp(web.title, a->title)) ? a->title : NULL;
  if (title) {
    free(web.title);
    web.title = strdup(title);
  }
  if (title || a->cursor != web.cursor) {
    web.cursor = a->cursor;
    web_present_window(web.selector, a->cursor, title);
  }
  return 0;
}

void platform_redraw(const App *a) {
  if (!web.gpu || zx_ui.hidden) {
    return;
  }
  web.images_pending = 0;
  AppClip damage;
  int changed = ui_damage_update(&web.damage, a, &damage);
  if (!changed && !web.exposed) {
    return;
  }
  char error[512];
  GpuScene *next = NULL;
  int width = (int)lround(a->w * web.density), height = (int)lround(a->h * web.density);
  if (changed) {
    // Keep the projection at the raster density even when the viewport rounds.
    web.capture.output_width = width;
    web.capture.output_height = height;
    gpu_pictures_begin(a, (float)web.density, 1);
    next = gpu_scene_capture(a, &web.capture, error, sizeof error);
    gpu_pictures_end(a);
  }
  if (changed && web_scene3d_captured) {
    web_scene3d_captured();
  }
  if (changed && !next) {
    const char *picture = gpu_pictures_error();
    web.damage.valid = 0;
    zx_error("GPU scene capture failed: %s", *picture ? picture : error);
  }
  int result =
      web_gpu_present(web.gpu, next, width, height, web.exposed, error, sizeof error);
  web.exposed = 0;
  if (result < 0) {
    web.damage.valid = 0;
    zx_error("WebGL 2 frame failed: %s", error);
  }
}

void platform_close(void) {
  if (web_scene3d_close && web_gpu_current(web.gpu)) {
    web_scene3d_close();
  }
  web_gpu_close(web.gpu);
  web.gpu = NULL;
  gpu_pictures_close();
  ui_damage_dispose(&web.damage);
  memset(&web.damage, 0, sizeof web.damage);
}

int platform_dropped(const char *out[], int max) {
  int taken = 0;
  while (taken < max && (out[taken] = web_dropped())) {
    taken++;
  }
  return taken;
}

int platform_poll(int timeout, int *x, int *y, unsigned long *key, char *text,
                  int capacity) {
  (void)timeout;
  (void)x;
  (void)y;
  (void)key;
  (void)text;
  (void)capacity;
  return 0;
}

unsigned platform_modifiers(void) {
  return web.modifiers;
}

const char *platform_text_input(void) {
  return web.typed ? web.typed : "";
}

/* The browser delivers committed text through keydown; it reports no
 * in-flight composition to the drawing code. */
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

void platform_clipboard_write(const char *text) {
  web_clipboard_write(text);
}

void platform_clipboard_read(void) {
  web_clipboard_read();
}

const char *platform_clipboard_text(void) {
  return web.clipboard ? web.clipboard : "";
}

static int status;

int web_ui_call(ZxNative fn, const ZxValue *args, size_t count, double *out) {
  ZxRuntime *r = zx_web_runtime();
  ZxValue result;
  if (zx_protected_call(r, zx_native_closure(r, fn, NULL, 0), args, count, &result)) {
    if (out) {
      *out = result.type == ZX_NUMBER ? result.number : 0;
    }
    return status = 1;
  }
  status = 0;
  char *text = zx_to_utf8(r, zx_error_words(r, result));
  snprintf(web.error, sizeof web.error, "%s", text ? text : "ZX UI call failed");
  free(text);
  return 0;
}

EMSCRIPTEN_KEEPALIVE const char *zx_web_ui_error(void) {
  return web.error;
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_reply(void) {
  return status;
}

static ZxValue open_ui(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  (void)count;
  int width = (int)args[0].number, height = (int)args[1].number;
  if (width > 0 && height > 0) {
    zx_ui.viewport_w = width;
    zx_ui.viewport_h = height;
  }
  zx_ui_open(r);
  zx_ui.html_input = 1;
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_open(const char *selector, int width, int height,
                                        double density) {
  free(web.selector);
  web.selector = strdup(selector);
  web.density = density > 0 ? density : 1;
  ZxValue args[] = {zx_number(width), zx_number(height)};
  return web.selector && web_ui_call(open_ui, args, 2, NULL);
}

static int frame_changed;

static ZxValue frame(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  /* Shown again, the page draws what changed while it was hidden. */
  zx_ui.refresh_pending |= zx_ui.hidden && !args[2].number;
  zx_ui.hidden = args[2].number != 0;
  frame_changed = zx_ui_frame(args[0].number);
  /* One frame can receive a whole shelf of sizes and pixels. Intrinsic sizes
   * affect layout, while decoded pixels only need the recorded scene again. */
  if (zx_ui.bundle && !zx_ui.hidden) {
    if (web.measure_pending) {
      web.measure_pending = 0;
      zx_ui_update_frame(args[0].number, 0);
      frame_changed = ZX_UI_CHANGED;
    } else if (web.images_pending) {
      zx_ui_redraw();
      if (!frame_changed) {
        frame_changed = ZX_UI_PIXELS;
      }
    }
  }
  return zx_number(zx_ui_frame_delay(frame_changed ? 0 : (int)args[1].number));
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_frame(double time, int unchanged, int hidden,
                                         int *out) {
  ZxValue args[] = {zx_number(time), zx_number(unchanged), zx_number(hidden)};
  double delay = -1;
  frame_changed = 0;
  int ok = web_ui_call(frame, args, 3, &delay);
  out[0] = frame_changed;
  out[1] = (int)delay;
  out[2] = zx_ui.bundle && zx_frames_background(&zx_ui.frames, zx_ui.bundle);
  status = ok;
  web_frame_end();
  return ok;
}

static void release_pointer(int kind, int x, int y, int type) {
  /* A mouse stays over the page after release. A consumed click can replace
   * its target, so allow hover on the new hit path even without another move.
   * Touch releases still clear their hover in the shared pointer code. */
  if (type == 0 && kind != 3) {
    zx_ui.pointer.moved = 1;
  }
  if (kind == 8) {
    zx_ui_pointer_tap(x, y);
  } else {
    zx_ui_pointer_up(x, y, kind == 3);
  }
}

static ZxValue pointer(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  int kind = (int)args[0].number, x = (int)args[1].number, y = (int)args[2].number;
  static const char *const types[] = {"mouse", "touch", "pen"};
  int type = (int)args[3].number;
  if (kind == 0) {
    return zx_number(zx_ui_pointer_down(x, y, types[type >= 0 && type < 3 ? type : 0]));
  }
  if (kind == 1) {
    zx_ui_pointer_move(x, y);
  } else if (kind == 2 || kind == 3 || kind == 8) {
    release_pointer(kind, x, y, type);
  } else if (kind == 4) {
    zx_ui_pointer_leave();
  } else if (kind == 5) {
    zx_ui_context_menu(x, y);
  } else if (kind == 6) {
    zx_ui_middle_press(x, y);
  } else if (kind == 7) {
    zx_ui_middle_release(x, y);
  } else if (kind == 9) {
    zx_ui_secondary_release(x, y);
  }
  return zx_number(0);
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_pointer(int kind, int x, int y, int type,
                                           unsigned modifiers) {
  web.modifiers = modifiers;
  ZxValue args[] = {zx_number(kind), zx_number(x), zx_number(y), zx_number(type)};
  double captured = 0;
  int ok = web_ui_call(pointer, args, 4, &captured);
  web.modifiers = 0;
  return status = ok ? captured != 0 : -1;
}

static const float *contact_points;

static ZxValue contacts(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  zx_ui_pointer_contacts(contact_points, (int)args[2].number, (int)args[1].number,
                         (int)args[0].number);
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_contacts(int phase, int changed, int count,
                                            const float *points, unsigned modifiers) {
  web.modifiers = modifiers;
  contact_points = points;
  ZxValue args[] = {zx_number(phase), zx_number(changed), zx_number(count)};
  int ok = web_ui_call(contacts, args, 3, NULL);
  contact_points = NULL;
  web.modifiers = 0;
  return ok;
}

static ZxValue key(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  zx_ui_key((unsigned long)args[0].number, platform_text_input());
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_key(unsigned key_code, const char *typed,
                                       unsigned modifiers) {
  web.modifiers = modifiers;
  web.typed = (char *)typed;
  ZxValue args[] = {zx_number(key_code)};
  int ok = web_ui_call(key, args, 1, NULL);
  web.typed = NULL;
  web.modifiers = 0;
  return ok;
}

static ZxValue offer_key(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)r;
  (void)self;
  (void)count;
  return zx_number(
      zx_ui_key_event((unsigned long)args[0].number, platform_text_input()));
}

/* The browser's own field enters this key, unless a key handler takes it.
 * Returns -1 for an error, otherwise whether one did. */
EMSCRIPTEN_KEEPALIVE int zx_web_ui_offer_key(unsigned key_code, const char *typed,
                                             unsigned modifiers) {
  web.modifiers = modifiers;
  web.typed = (char *)typed;
  ZxValue args[] = {zx_number(key_code)};
  double taken = 0;
  int ok = web_ui_call(offer_key, args, 1, &taken);
  web.typed = NULL;
  web.modifiers = 0;
  return status = ok ? taken != 0 : -1;
}

/* Enter and Space on a focused semantic proxy reach its key handlers first,
 * in the same order as zx_ui_key on native hosts. A text control such as a
 * terminal consumes them. Only an unhandled key activates the proxy. */
static ZxValue activate_key(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)count;
  if (zx_ui_key_event((unsigned long)args[1].number, platform_text_input())) {
    return zx_void();
  }
  return web_semantic_activate(r, self, args, 1);
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_activate_key(int source, unsigned key_code,
                                                const char *typed, unsigned modifiers) {
  web.modifiers = modifiers;
  web.typed = (char *)typed;
  ZxValue args[] = {zx_number(source), zx_number(key_code)};
  int ok = web_ui_call(activate_key, args, 2, NULL);
  web.typed = NULL;
  web.modifiers = 0;
  return ok;
}

static ZxValue scroll(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  zx_ui_pan((int)args[0].number, (int)args[1].number);
  return zx_void();
}

static ZxValue wheel(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  int x = (int)args[0].number, y = (int)args[1].number;
  if (!zx_ui.pointer.valid || zx_ui.pointer.x != x || zx_ui.pointer.y != y) {
    zx_ui_pointer_move(x, y);
  }
  /* The browser zooms the page with Control, unless a handler takes the wheel. */
  return zx_number(zx_ui_wheel_delta((int)args[2].number, (int)args[3].number,
                                     !(platform_modifiers() & PlatformControl)));
}

/* Returns -1 for an error, otherwise whether a handler took the wheel. */
EMSCRIPTEN_KEEPALIVE int zx_web_ui_wheel(int x, int y, int dx, int dy,
                                         unsigned modifiers) {
  web.modifiers = modifiers;
  ZxValue args[] = {zx_number(x), zx_number(y), zx_number(dx), zx_number(dy)};
  double taken = 0;
  int ok = web_ui_call(wheel, args, 4, &taken);
  web.modifiers = 0;
  return status = ok ? taken != 0 : -1;
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_scroll(int dx, int dy) {
  ZxValue args[] = {zx_number(dx), zx_number(dy)};
  return web_ui_call(scroll, args, 2, NULL);
}

static ZxValue yield(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  return zx_number(zx_ui_pointer_yield((int)args[0].number, (int)args[1].number,
                                       (int)args[2].number, (int)args[3].number));
}

/* Returns -1 for an error, otherwise whether the pressed element lets go of the
 * finger. */
EMSCRIPTEN_KEEPALIVE int zx_web_ui_yield(int x, int y, int dx, int dy) {
  ZxValue args[] = {zx_number(x), zx_number(y), zx_number(dx), zx_number(dy)};
  double yields = 0;
  int ok = web_ui_call(yield, args, 4, &yields);
  return status = ok ? yields != 0 : -1;
}

static ZxValue pan_end(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  zx_ui_pan_end(args[0].number, args[1].number, args[2].number, web.density);
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_pan_end(double x, double y, double slowest) {
  ZxValue args[] = {zx_number(x), zx_number(y), zx_number(slowest)};
  return web_ui_call(pan_end, args, 3, NULL);
}

static ZxValue pan_touch(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)r;
  (void)self;
  (void)count;
  return zx_number(zx_ui_pan_touch((int)args[0].number, (int)args[1].number));
}

/* Returns -1 for an error, otherwise whether the touch holds gliding contents and so
 * is no press. */
EMSCRIPTEN_KEEPALIVE int zx_web_ui_pan_touch(int x, int y) {
  ZxValue args[] = {zx_number(x), zx_number(y)};
  double held = 0;
  int ok = web_ui_call(pan_touch, args, 2, &held);
  return status = ok ? held != 0 : -1;
}

static ZxValue resize(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  zx_ui_resize((int)args[0].number, (int)args[1].number);
  zx_ui_frame(emscripten_get_now());
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_resize(int width, int height, double density) {
  if (density > 0 && density != web.density) {
    web.density = density;
    web.text.scale = (float)density;
    web.capture.scale = (float)density;
    web.damage.valid = 0;
  }
  web.exposed = 1;
  ZxValue args[] = {zx_number(width), zx_number(height)};
  return web_ui_call(resize, args, 2, NULL);
}

/* The tab is hidden: draw nothing until a frame says that it is shown, and keep only
 * the pictures that are needed at once then. */
EMSCRIPTEN_KEEPALIVE void zx_web_ui_hide(void) {
  zx_ui.hidden = 1;
  gpu_pictures_trim(1, 1);
  web_gpu_sweep(web.gpu);
}

/* A preference or device property of the browser, for CSS media queries. */
EMSCRIPTEN_KEEPALIVE int zx_web_ui_media(const char *name, const char *value) {
  if (!strcmp(name, "pointer")) {
    zx_ui.dialogs.touch = !strcmp(value, "coarse");
  }
  return css_media_feature(name, value);
}

static ZxValue paste(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  if (zx_ui.focused_input && zx_ui.paste_target &&
      !strcmp(zx_ui.focused_input, zx_ui.paste_target)) {
    if (*platform_clipboard_text()) {
      zx_ui_input_insert(platform_clipboard_text());
    }
    zx_ui_update();
  }
  free(zx_ui.paste_target);
  zx_ui.paste_target = NULL;
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_paste(const char *text) {
  free(web.clipboard);
  web.clipboard = strdup(text);
  return web.clipboard && web_ui_call(paste, NULL, 0, NULL);
}

static ZxValue update(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  zx_ui_update();
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_update(void) {
  return web_ui_call(update, NULL, 0, NULL);
}

/* The page has loaded a font that texts may already have asked for. */
EMSCRIPTEN_KEEPALIVE int zx_web_ui_fonts(void) {
  memset(web.heights, 0, sizeof web.heights);
  memset(web.widths, 0, sizeof web.widths);
  web_gpu_forget_text();
  if (zx_ui.bundle) {
    bundle_layout_forget(zx_ui.bundle);
  }
  web.damage.valid = 0;
  return web_ui_call(update, NULL, 0, NULL);
}

static ZxValue close_ui(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  zx_ui_close();
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_close(void) {
  int ok = web_ui_call(close_ui, NULL, 0, NULL);
  free(web.selector);
  free(web.title);
  free(web.clipboard);
  web.selector = web.title = web.clipboard = NULL;
  web.cursor = -1;
  web.nfontstacks = 0;
  memset(web.heights, 0, sizeof web.heights);
  memset(web.widths, 0, sizeof web.widths);
  return ok;
}
