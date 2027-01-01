#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* struct ucred and accept4 in handover.h */
#endif
#include "../../ui/text_layout.h"
#include "internal.h"
#include "../styles.h"
#include "../../../modules/json/host.h"
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef _WIN32
#include "../../platform/windows/host.h"
#elif !defined(__EMSCRIPTEN__)
#include <sys/mman.h>
#endif
#ifdef __ANDROID__
#include <android/log.h>
#elif defined(__linux__)
#define ZX_UI_STOPS_THREADS
#include <pthread.h>
#include <time.h>
#endif

ZxUiState zx_ui = {.editor_preferred_x = -1};

/* Monotonic nanoseconds match the GPU and input clocks. Intervals can
 * overlap across threads, so keep both endpoints for each pass. */
void zx_ui_frame_span(const char *phase, double start) {
  double end = zx_frame_clock();
#ifdef __ANDROID__
  __android_log_print(ANDROID_LOG_INFO, "ZX_UI_WORK", "ZX_UI_WORK\t%s\t%.0f\t%.0f",
                      phase, start * 1e6, end * 1e6);
#else
  fprintf(stderr, "ZX_UI_WORK\t%s\t%.0f\t%.0f\n", phase, start * 1e6, end * 1e6);
#endif
}

/* Only report long background phases. Logging every empty poll would
 * perturb display timing and evict the input that started the trace. */
static void slow_phase(const char *phase, double start) {
  if (zx_ui.frame_timing && zx_frame_clock() - start >= 1) {
    zx_ui_frame_span(phase, start);
  }
}

static void write_log(const char *fmt, va_list ap) {
#ifdef __ANDROID__
  __android_log_vprint(ANDROID_LOG_ERROR, "Ziran UI", fmt, ap);
#else
  fputs("ziran UI: ", stderr);
  vfprintf(stderr, fmt, ap);
#endif
  fputc('\n', stderr);
}

void bundle_note(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  write_log(fmt, ap);
  va_end(ap);
}

/* Weak so a package that ships its own (for standalone native builds)
   still links beside the shared runtime: the strongest definition wins.
   PE-COFF has no usable weak definitions — MinGW ld leaves every
   reference to it unresolved, even inside the defining object — so a
   Windows link keeps the strong symbol and would report a duplicate
   loudly if a package definition ever joined it. */
#if !defined(_WIN32)
__attribute__((weak))
#endif
void bundle_fatal(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  write_log(fmt, ap);
  va_end(ap);
  zx_exit(1);
}

Bundle *bundle_active(void) {
  return zx_ui.bundle;
}

void bundle_run_handler(Bundle *b, int event, int arg) {
  (void)b;
  (void)arg;
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    if (zx_ui.bundle->node[i].event == event &&
        (!ui_dialog_allows(zx_ui.bundle, i) ||
         zx_ui_node_flag(&zx_ui.bundle->node[i], SEM_DISABLED) ||
         zx_ui_node_flag(&zx_ui.bundle->node[i], SEM_ARIA_DISABLED))) {
      return;
    }
  }
  if (event >= 0 && (size_t)event < zx_ui.events.heap->length) {
    zx_call(zx_ui.runtime, zx_ui.events.heap->items[event], NULL, 0);
  }
}

static ZxValue ui_viewport(ZxRuntime *r) {
  ZxValue keys[] = {zx_utf8(r, "width"), zx_utf8(r, "height"), zx_utf8(r, "maximized"),
                    zx_utf8(r, "fullscreen"), zx_utf8(r, "focused")};
  int width = DEFAULT_WIDTH, height = DEFAULT_HEIGHT;
  if (zx_ui.viewport_w > 0 && zx_ui.viewport_h > 0) {
    width = zx_ui.viewport_w;
    height = zx_ui.viewport_h;
  } else if (zx_ui.bundle && zx_ui.bundle->scene.w > 0) {
    width = zx_ui.bundle->scene.w;
    height = zx_ui.bundle->scene.h;
  }
  int state = zx_ui.window_state;
  ZxValue values[] = {zx_number(width), zx_number(height),
                      zx_boolean((state & PlatformStateMaximized) != 0),
                      zx_boolean((state & PlatformStateFullscreen) != 0),
                      zx_boolean((state & PlatformStateFocused) != 0)};
  return zx_object(r, keys, values, 5);
}

static ZxValue ui_monitor_bounds(ZxRuntime *r) {
  int x, y, width, height;
  if (!platform_monitor_bounds(&x, &y, &width, &height)) {
    return zx_void();
  }
  double scale = 1;
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
  scale = platform_display_scale();
#endif
  ZxValue keys[] = {zx_utf8(r, "x"), zx_utf8(r, "y"), zx_utf8(r, "width"),
                    zx_utf8(r, "height"), zx_utf8(r, "scale")};
  ZxValue values[] = {zx_number(x), zx_number(y), zx_number(width), zx_number(height),
                      zx_number(scale)};
  return zx_object(r, keys, values, 5);
}

static int ui_window_bounds(ZxRuntime *r, int x, int y, int width, int height) {
  (void)r;
  return platform_window_bounds(x, y, width, height);
}

static ZxValue ui_bounds(ZxRuntime *r, const char *id) {
  UiBox box;
  if (!ui_bounds_read(&zx_ui.measurements, id, &box)) {
    return zx_void();
  }
  const UiBoxDetails more = ui_bounds_details(&zx_ui.measurements, id);

  const struct {
    const char *name;
    int value;
  } parts[] = {{"x", box.x},
               {"y", box.y},
               {"width", box.width},
               {"height", box.height},
               {"offsetX", more.offset_x},
               {"offsetY", more.offset_y},
               {"borderTop", more.border[0]},
               {"borderRight", more.border[1]},
               {"borderBottom", more.border[2]},
               {"borderLeft", more.border[3]},
               {"scrollX", more.scroll_x},
               {"scrollY", more.scroll_y},
               {"scrollWidth", more.scroll_width},
               {"scrollHeight", more.scroll_height}};

  enum { COUNT = sizeof parts / sizeof *parts };

  ZxValue keys[COUNT + 1], values[COUNT + 1];
  for (int i = 0; i < COUNT; i++) {
    keys[i] = zx_utf8(r, parts[i].name);
    values[i] = zx_number(parts[i].value);
  }
  keys[COUNT] = zx_utf8(r, "scrollEdgeActive");
  values[COUNT] = zx_boolean(zx_ui_edge_active(id));
  return zx_object(r, keys, values, COUNT + 1);
}

static void ui_focus(ZxRuntime *r, const char *id, int caret, int has_caret) {
  (void)r;
  free(zx_ui.pending_focus);
  zx_ui.pending_focus = strdup(id);
  if (!zx_ui.pending_focus) {
    zx_error("cannot allocate focus request");
  }
  zx_ui.pending_caret_valid = has_caret;
  zx_ui.pending_caret = caret;
  if (has_caret) {
    zx_ui.pending_caret_token++;
  }
}

static ZxValue ui_dropped(ZxRuntime *r) {
  const char *paths[32];
  int count = platform_dropped(paths, 32);
  if (count <= 0) {
    return zx_array(r, NULL, 0);
  }
  ZxValue values[32];
  for (int i = 0; i < count; i++) {
    values[i] = zx_utf8(r, paths[i]);
    free((void *)paths[i]);
  }
  return zx_array(r, values, (size_t)count);
}

#ifndef __ANDROID__
static int ui_window_close(ZxRuntime *r, int force) {
  (void)r;
  if (force) {
    zx_ui.close_accepted = 1;
  } else {
    zx_ui.close_requested = 1;
  }
  return 1;
}

static int close_requested(void) {
  if (zx_ui.close_accepted) {
    return 1;
  }
  if (!zx_ui.close_requested) {
    return 0;
  }
  zx_ui.close_requested = 0;
  if (zx_ui.close_event < 0) {
    return 1;
  }
  ZxValue callback = zx_ui.events.heap->items[zx_ui.close_event];
  ZxValue answer = zx_call(zx_ui.runtime, callback, NULL, 0);
  if (answer.type != ZX_BOOLEAN) {
    zx_error("window onCloseRequest must return a boolean");
  }
  if (answer.number != 0 || zx_ui.close_accepted) {
    return 1;
  }
  zx_ui_update();
  return 0;
}
#endif

#include "handover.h"

/* Site URLs refer exclusively to resources packed with this program. Keep
 * paths in native storage so they survive VM collections and tree rebuilds. */
static CssResource *site_files;
static size_t site_count;
CssFontFace zx_ui_font_face;

int zx_ui_is_site(void) {
  return site_files != NULL;
}

int zx_ui_site_resource(const char *base, const char *url, CssResource *out) {
  static const char prefix_url[] = "ziran-resource:";
  if (zx_ui.runtime && !strncmp(url, prefix_url, sizeof prefix_url - 1)) {
    const char *number = url + sizeof prefix_url - 1;
    if (!*number || number[strspn(number, "0123456789")]) {
      return 0;
    }
    unsigned long index = strtoul(number, NULL, 10);
    const ZxProgram *program = &zx_ui.runtime->program;
    if (index >= program->resource_count) {
      return 0;
    }
    const ZxResource *resource = &program->resources[index];
    *out = (CssResource){url, resource->mime, resource->bytes, resource->length,
                         (int)index};
    return 1;
  }
  if (!site_count || !*url || !strncmp(url, "//", 2) ||
      url[strcspn(url, "/?#:")] == ':') {
    return 0;
  }
  const char *slash = base && *url != '/' ? strrchr(base, '/') : NULL;
  size_t prefix = slash ? (size_t)(slash - base + 1) : 0;
  char *path = malloc(prefix + strlen(url) + 1);
  if (!path) {
    zx_error("out of memory");
  }
  if (prefix) {
    memcpy(path, base, prefix);
  }
  size_t used = prefix;
  while (*url && *url != '?' && *url != '#') {
    size_t n = strcspn(url, "/?#");
    if (n == 2 && !strncmp(url, "..", 2)) {
      if (used) {
        used--;
        while (used && path[used - 1] != '/') {
          used--;
        }
      }
    } else if (n && !(n == 1 && *url == '.')) {
      memcpy(path + used, url, n);
      used += n;
      if (url[n] == '/') {
        path[used++] = '/';
      }
    }
    url += n + (url[n] == '/');
  }
  path[used] = 0;
  for (size_t i = 0; i < site_count; i++) {
    if (!strcmp(site_files[i].path, path)) {
      *out = site_files[i];
      free(path);
      return 1;
    }
  }
  free(path);
  return 0;
}

static void site_open(ZxRuntime *r) {
  const ZxProgram *p = &r->program;
  if (!p->resource_count) {
    return;
  }
  const ZxResource *index = &p->resources[p->resource_count - 1];
  if (strcmp(index->mime, "application/vnd.ziran.site+json")) {
    return;
  }
  ZiranJsonHostResult parsed = ziran_json_host_read(
      r, zx_utf8_bytes(r, (const char *)index->bytes, index->length));
  if (parsed.error) {
    zx_error("invalid site JSON at %zu: %s", parsed.offset, parsed.error);
  }
  ZxValue manifest = parsed.value;
  ZxRoots roots = {r->roots, &manifest, 1};
  r->roots = &roots;
  ZxValue files = zx_get(r, manifest, zx_utf8(r, "files"));
  if (files.type != ZX_ARRAY) {
    zx_error("invalid site file table");
  }
  site_count = files.heap->length;
  site_files = calloc(site_count, sizeof *site_files);
  if (site_count && !site_files) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < site_count; i++) {
    ZxValue pair = files.heap->items[i];
    if (pair.type != ZX_ARRAY || pair.heap->length != 2 ||
        pair.heap->items[0].type != ZX_STRING) {
      zx_error("invalid site file record");
    }
    ZxValue id = pair.heap->items[1];
    if (id.type != ZX_NUMBER ||
        !(id.number >= 0 && id.number < p->resource_count - 1) ||
        floor(id.number) != id.number) {
      zx_error("invalid site file index");
    }
    const ZxResource *file = &p->resources[(uint32_t)id.number];
    site_files[i] = (CssResource){zx_to_utf8(r, pair.heap->items[0]), file->mime,
                                  file->bytes, file->length, (int)id.number};
  }
  r->roots = roots.parent;
  css_resources(zx_ui_site_resource, zx_ui_font_face);
}

static int ui_wake(ZxRuntime *r, int descriptor, int on) {
  (void)r;
  return platform_wake(descriptor, on);
}

#ifdef ZX_UI_STOPS_THREADS
enum { STOP_SECONDS = 2 };

static pthread_t window_thread;

/* A graphics driver that never returns must not keep the process alive. */
static void *exit_anyway(void *status) {
  nanosleep(&(struct timespec){.tv_sec = STOP_SECONDS}, NULL);
  _Exit(*(int *)status);
}

/* A program may exit while the drawing thread still opens the display. Unloading
   the graphics libraries under it crashes, so the window closes first. */
static void stop_threads(int status) {
  static int code;
  pthread_t limit;
  if (!pthread_equal(pthread_self(), window_thread)) {
    return;
  }
  code = status;
  /* Save now: the limit skips exit handlers, and a driver's own run first. */
  ZxRuntime *r = zx_ui.runtime;
  if (r && r->flush_services) {
    r->flush_services(r);
  }
  fflush(NULL);
  if (!pthread_create(&limit, NULL, exit_anyway, &code)) {
    platform_close();
    pthread_cancel(limit);
    pthread_join(limit, NULL);
  }
}
#endif

/* A program whose first module waits promises its view. Nothing can be shown before. */
static void wait_for_view(ZxRuntime *r) {
#ifndef ZX_NO_ASYNC
  if (!zx_is_promise(r->root)) {
    return;
  }
  while (!zx_promise_settled(r->root)) {
    double timer = zx_async_pump(r) ? 0 : zx_ui_timers ? zx_ui_timers(r, 1) : -1;
    if (timer == 0) {
      continue;
    }
    if (timer < 0 && (!zx_async_pending(r) || zx_async_stuck(r))) {
      zx_async_check_root(r);
    }
    double wait = 1000.0 * timer, limit = zx_async_wait_us(r);
    usleep(timer > 0 && wait < limit ? (unsigned)wait + 1 : (unsigned)limit);
  }
  ZxValue view = zx_promise_value(r->root);
  if (zx_promise_rejected(r->root)) {
    zx_throw(r, view);
  }
  r->root = view;
#else
  (void)r;
#endif
}

/* Register or raise a persistent layer, or read its current client size. */
static ZxValue panel_window(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (n != 2 || args[0].type != ZX_STRING || args[1].type != ZX_STRING) {
    zx_error("window.panel expects id and title");
  }
#if defined(__linux__) && !defined(__ANDROID__)
  int open = args[1].heap->length != 0;
  PopoverState *p = &zx_ui.popovers;
  char *id = zx_to_utf8_bytes(r, args[0], NULL);
  int slot = -1;
  for (int i = 0; i < APP_PANELS; i++) {
    if (!p->panels[i].serial) {
      if (slot < 0 && open) {
        slot = i;
      }
    } else if (!strcmp(p->panels[i].id, id)) {
      slot = i;
      break;
    }
  }
  if (!*id || strlen(id) >= sizeof p->panels[0].id) {
    slot = -1;
  }
  if (slot >= 0 && open) {
    char *title = zx_to_utf8_bytes(r, args[1], NULL);
    if (!p->panels[slot].serial) {
      strcpy(p->panels[slot].id, id);
      p->panels[slot].serial = ++p->next_serial;
      p->panels[slot].width = 960;
      p->panels[slot].height = 680;
    }
    snprintf(p->panels[slot].title, sizeof p->panels[slot].title, "%s", title);
    p->panels[slot].raise++;
    free(title);
  }
  free(id);
  if (slot >= 0) {
    ZxValue keys[] = {zx_utf8(r, "width"), zx_utf8(r, "height")};
    ZxValue values[] = {zx_number(p->panels[slot].width),
                        zx_number(p->panels[slot].height)};
    return zx_object(r, keys, values, 2);
  }
#endif
  return zx_null();
}

/* Select the persistent popover to present in a second desktop window. The
 * layer owns its lifetime and its usual dismissal handler. */
static ZxValue detach_popover(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)self;
  if ((n != 1 && n != 2) || args[0].type != ZX_STRING || args[0].heap->length > 128 ||
      (n == 2 && (args[1].type != ZX_STRING || args[1].heap->length > 128))) {
    zx_error(
        "window.detachPopover requires a popover ID and an optional drag handle ID");
  }
#if defined(__linux__) && !defined(__ANDROID__)
  char *id = zx_to_utf8_bytes(r, args[0], NULL);
  free(zx_ui.popovers.picture_id);
  zx_ui.popovers.picture_id = id;
  free(zx_ui.popovers.picture_handle);
  zx_ui.popovers.picture_handle = n == 2 ? zx_to_utf8_bytes(r, args[1], NULL) : NULL;
  return zx_boolean(1);
#else
  (void)r;
  return zx_boolean(0);
#endif
}

static ZxValue window_position(ZxRuntime *r, ZxValue self, const ZxValue *args,
                               size_t n) {
  (void)self;
  (void)args;
  (void)n;
#if defined(__linux__) && !defined(__ANDROID__) && !defined(ZX_EMBEDDED_VIEW)
  int x, y;
  if (platform_window_position(&x, &y)) {
    ZxValue keys[] = {zx_utf8(r, "x"), zx_utf8(r, "y")};
    ZxValue values[] = {zx_number(x), zx_number(y)};
    return zx_object(r, keys, values, 2);
  }
#endif
  (void)r;
  return zx_void();
}

static ZxValue window_control(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)self;
  if (n != 1 || args[0].type != ZX_STRING || args[0].heap->length > 1024) {
    zx_error("window.control requires an action name");
  }
#if defined(__linux__) && !defined(__ANDROID__) && !defined(ZX_EMBEDDED_VIEW)
  char *action = zx_to_utf8_bytes(r, args[0], NULL);
  int accepted = platform_window_control(action);
  free(action);
  return zx_boolean(accepted);
#else
  (void)r;
  return zx_boolean(0);
#endif
}

/* window.textSize(text, size, weight): the width and height of a line in the window's
 * font, or void while there is no window yet. Layout events come after that. */
static ZxValue text_size(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)self;
  if (count != 3 || args[0].type != ZX_STRING || args[1].type != ZX_NUMBER ||
      args[2].type != ZX_NUMBER || !(args[1].number > 0)) {
    zx_error("window.textSize requires a text, a font size and a weight");
  }
  if (!zx_ui.measures_text) {
    return zx_void();
  }
  platform_use_fonts(&zx_ui.bundle->scene);
  const float size = (float)args[1].number;
  const int weight = (int)(args[2].number / 10);
  const PlatformFontMetrics metrics = platform_font_metrics(0, size, weight, 0);
  const char *text = zx_ui_text_value(args[0]);
  return zx_array(
      r,
      (ZxValue[]){zx_number(platform_text_width(0, size, weight, 0, 0, text)),
                  zx_number(metrics.ascent + metrics.descent)},
      2);
}

/* Closing a view detaches its callbacks, but its bindings live until the runtime
 * is disposed. Only reuse our own bindings when the same runtime opens again. */
static void prepare_binding(ZxRuntime *r, const char *name, ZxNative function) {
  for (size_t i = 0; i < r->native_count; i++) {
    const ZxNativeEntry *entry = &r->natives[i];
    if (entry->function == function && entry->name && !strcmp(entry->name, name)) {
      return;
    }
  }
  zx_register_native(r, name, function);
}

void zx_ui_prepare(ZxRuntime *r) {
  /* The runner resolves cold native imports before the first frame. */
  prepare_binding(r, "window.textSize", text_size);
  prepare_binding(r, "window.panel", panel_window);
  prepare_binding(r, "window.detachPopover", detach_popover);
  prepare_binding(r, "window.control", window_control);
  prepare_binding(r, "window.position", window_position);
  prepare_binding(r, "window.handOver", hand_over);
  prepare_binding(r, "window.handedOver", handed_over);
  r->viewport = ui_viewport;
  r->monitor_bounds = ui_monitor_bounds;
#ifndef __EMSCRIPTEN__
  r->hold_motion = platform_hold;
#endif
}

#ifdef _WIN32
void *zx_ui_reserve(size_t size) {
  return zx_windows_reserve(size);
}

int zx_ui_commit(void *from, void *to) {
  return zx_windows_commit(from, to);
}

void zx_ui_release(void *table, size_t size) {
  (void)size;
  zx_windows_release(table);
}
#elif defined(__EMSCRIPTEN__)
/* WebAssembly memory has no pages to withhold. */
void *zx_ui_reserve(size_t size) {
  return calloc(1, size);
}

int zx_ui_commit(void *from, void *to) {
  (void)from;
  (void)to;
  return 1;
}

void zx_ui_release(void *table, size_t size) {
  (void)size;
  free(table);
}
#else
void *zx_ui_reserve(size_t size) {
  void *table =
      mmap(NULL, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  return table == MAP_FAILED ? NULL : table;
}

/* Gives memory to every page that holds a byte of the range. */
int zx_ui_commit(void *from, void *to) {
  if (from >= to) {
    return 1;
  }
  uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
  char *start = (char *)((uintptr_t)from & ~(page - 1));
  return !mprotect(start, (size_t)((char *)to - start), PROT_READ | PROT_WRITE);
}

void zx_ui_release(void *table, size_t size) {
  if (table) {
    munmap(table, size);
  }
}
#endif

/* Each table of the Bundle gets memory for at least twice the entries it had,
 * so a scene that grows asks only a few times. */
static void bundle_grow(AppRoom *room, int kind, int count) {
  static const int most[APP_ROOMS] = {
      [APP_ROOM_TEXT] = MAX_TEXT,          [APP_ROOM_BUTTON] = MAX_BUTTON,
      [APP_ROOM_RECT] = MAX_RECT,          [APP_ROOM_IMAGE] = MAX_IMAGE,
      [APP_ROOM_PAINT] = MAX_PAINT,        [APP_ROOM_NODE] = BUNDLE_MAX_NODE,
      [APP_ROOM_STYLE] = BUNDLE_MAX_STYLE, [APP_ROOM_LINE] = MAX_TEXT + MAX_BUTTON};
  if (kind < 0 || kind >= APP_ROOMS || count > most[kind]) {
    bundle_fatal("table %d has no entry %d", kind, count);
  }
  Bundle *b = (Bundle *)((char *)room - offsetof(Bundle, scene.room));
  int from = room->ready[kind], to = from < 32 ? 64 : 2 * from;
  to = to < count ? count : to;
  to = to < most[kind] ? to : most[kind];
#define GROW(table) zx_ui_commit(&(table)[from], &(table)[to])
  int grown = 0;
  switch (kind) {
  case APP_ROOM_TEXT:
    grown = GROW(b->scene.text);
    break;
  case APP_ROOM_BUTTON:
    grown = GROW(b->scene.button);
    break;
  case APP_ROOM_RECT:
    grown = GROW(b->scene.rect);
    break;
  case APP_ROOM_IMAGE:
    grown = GROW(b->scene.image);
    break;
  case APP_ROOM_PAINT:
    grown = GROW(b->scene.paint);
    break;
  case APP_ROOM_NODE:
    grown = GROW(b->node) && GROW(b->child);
    zx_ui_tree_fit(to);
    break;
  case APP_ROOM_STYLE:
    grown = GROW(b->style);
    break;
  case APP_ROOM_LINE:
    grown = GROW(b->linepool);
    break;
  }
#undef GROW
  if (!grown) {
    bundle_fatal("out of memory");
  }
  room->ready[kind] = to;
}

/* The Bundle is reserved whole. Its counts, scene fields and small tables get
 * memory now, the large tables as they fill. The list follows the order of the
 * fields. */
static Bundle *bundle_open(void) {
  Bundle *b = zx_ui_reserve(sizeof *b);
  if (!b) {
    return NULL;
  }
  char *tables[][2] = {
      {(char *)b->scene.text, (char *)(b->scene.text + MAX_TEXT)},
      {(char *)b->scene.button, (char *)(b->scene.button + MAX_BUTTON)},
      {(char *)b->scene.rect, (char *)(b->scene.rect + MAX_RECT)},
      {(char *)b->scene.image, (char *)(b->scene.image + MAX_IMAGE)},
      {(char *)b->scene.paint, (char *)(b->scene.paint + MAX_PAINT)},
      {(char *)b->node, (char *)(b->node + BUNDLE_MAX_NODE)},
      {(char *)b->child, (char *)(b->child + BUNDLE_MAX_NODE)},
      {(char *)b->style, (char *)(b->style + BUNDLE_MAX_STYLE)},
      {(char *)b->linepool, (char *)(b->linepool + MAX_TEXT + MAX_BUTTON)}};
  char *at = (char *)b;
  for (size_t i = 0; i < sizeof tables / sizeof *tables; i++) {
    if (!zx_ui_commit(at, tables[i][0])) {
      zx_ui_release(b, sizeof *b);
      return NULL;
    }
    at = tables[i][1];
  }
  if (!zx_ui_commit(at, (char *)(b + 1))) {
    zx_ui_release(b, sizeof *b);
    return NULL;
  }
  b->scene.room.grow = bundle_grow;
  return b;
}

/* The compiler stores ziran.toml's [app] renderer in the image as "cpu" or "gpu". */
static int image_renderer(const ZxProgram *p) {
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *resource = &p->resources[i];
    if (!strcmp(resource->mime, "application/vnd.ziran.renderer") &&
        resource->length == 3) {
      if (!memcmp(resource->bytes, "cpu", 3)) {
        return PlatformRendererCpu;
      }
      if (!memcmp(resource->bytes, "gpu", 3)) {
        return PlatformRendererGpu;
      }
    }
  }
  return 0;
}

/* The user's preferences that the desktop reports, for CSS media queries. The web
 * host does the same from the browser's matchMedia. */
static void ui_media(void) {
#ifdef _WIN32
  static const char *const features[] = {"prefers-color-scheme",
                                         "prefers-reduced-motion"};
  for (size_t i = 0; i < sizeof features / sizeof *features; i++) {
    css_media_feature(features[i], platform_media(features[i]));
  }
#endif
}

static double collection_at;

/* A collection can start at any allocation, not only between frames. */
static void time_collection(ZxRuntime *r, int stage) {
  (void)r;
  if (stage) {
    slow_phase(stage == 1 ? "collection-mark" : "collection-free", collection_at);
  }
  collection_at = zx_frame_clock();
}

void zx_ui_open(ZxRuntime *r) {
#if defined(__ANDROID__) && ZIRAN_ANDROID_FRAME_TIMING
  zx_ui.frame_timing = 1;
#endif
  if (zx_ui.frame_timing) {
    r->collecting = time_collection;
  }
  wait_for_view(r);
  css_reset();
  site_open(r);
  css_add_text(
      "@layer -ziran {"
      ":where(pre,textarea){white-space:pre-wrap}"
      ":where(dialog){background:var(--mui-surface-raised,#ffffff)}"
      ":where(select:-ziran-listed){display:inline-block;box-sizing:border-box;"
      "padding:0;border:1px solid #767676;overflow:hidden auto;white-space:nowrap}"
      ":where(select:-ziran-listed:disabled){opacity:.7}"
      ":where(select:-ziran-listed:disabled :-ziran-listed){color:gray}"
      ":where(option:-ziran-listed){padding:0 2px 1px}"
      ":where(optgroup:-ziran-listed){padding:0;font-weight:bold}"
      ":where(optgroup:-ziran-listed option){padding-left:20px;font-weight:normal}"
      ":where(option:-ziran-listed:disabled){color:gray}"
      ":where(option:-ziran-listed:checked){background:rgba(128,128,128,.386)}"
      ":where(select:-ziran-listed:focus option:checked)"
      "{background:#1967d2;color:white}"
      ":where(option:-ziran-marked){outline:1px "
      "solid;outline-offset:-1px}"
      "}");
  zx_ui.stylesheet_count = 0;
  zx_ui.runtime = r;
  zx_ui.bundle = bundle_open();
  if (!zx_ui.bundle) {
    zx_error("out of memory");
  }
  /* Standalone scenes can open without the runner's prelink phase. */
  if (r->viewport != ui_viewport) {
    zx_ui_prepare(r);
  }
  r->window_bounds = ui_window_bounds;
  r->bounds = ui_bounds;
  r->dropped = ui_dropped;
  r->focus = ui_focus;
  r->wake = ui_wake;
  zx_ui.close_requested = zx_ui.close_accepted = 0;
#ifndef __ANDROID__
  r->window_close = ui_window_close;
#endif
  ui_bounds_begin(&zx_ui.measurements, zx_ui.scroll_y);
  if (zx_ui.viewport_w > 0 && zx_ui.viewport_h > 0) {
    css_viewport(zx_ui.viewport_w, zx_ui.viewport_h);
  }
  ui_media();
#ifdef _WIN32
  zx_ui_scrollbars(ZX_UI_DESK_BARS, 0);
#endif
  /* The display interval can arrive after startup. Measure construction
   * separately from platform_open, which is never part of a restore. */
  double tree_start = zx_ui_prepared ? zx_frame_clock() : 0;
  zx_ui_tree_refresh();
  zx_ui.visible_rebuild_ms = tree_start ? zx_frame_clock() - tree_start : 0;
  PlatformWindowOptions options = zx_ui.window_options;
  options.renderer = image_renderer(&r->program);
#ifdef ZX_UI_HANDS_OVER
  handover_window(&options, &zx_ui.bundle->scene);
#endif
  platform_window_options(&options);
  if (!platform_open(&zx_ui.bundle->scene)) {
    zx_error("cannot open UI platform");
  }
  zx_ui.measures_text = 1;
#ifdef ZX_UI_STOPS_THREADS
  window_thread = pthread_self();
  zx_before_exit = stop_threads;
#endif
  double now = zx_frame_clock();
  zx_ui_motion_refresh(now);
  zx_ui_update_frame(now, 0);
}

enum { QUIET_FRAMES = 30, QUIET_INTERVAL = 250 };

double (*zx_ui_timers)(ZxRuntime *, int run);
void (*zx_ui_idle)(void);

/* Run the script timers that are due. A timer that queues another one shares the
 * frame's budget with ready tasks, so input and drawing still get their turn. */
static int run_timers(ZxRuntime *r) {
  int ran = 0;
  while (zx_ui_timers && ran < ZX_FRAME_TASK_LIMIT && zx_ui_timers(r, 1) == 0) {
    ran++;
#ifndef ZX_NO_ASYNC
    zx_async_step(r, ZX_FRAME_TASK_LIMIT);
#endif
    /* Finish the callback and its microtasks, then let a queued touch run
     * before another timer. Due timers keep the next frame scheduled. */
    if (zx_ui_input_waiting && zx_ui_input_waiting()) {
      break;
    }
  }
  return ran;
}

/* The WebAssembly C executor is built without the ZX async scheduler. */
static int ui_work_pending(void) {
#ifndef ZX_NO_ASYNC
  if (zx_async_ready(zx_ui.runtime)) {
    return 1;
  }
#endif
  return zx_ui_motion_pending();
}

static int frame_delay(int unchanged, int proved) {
  if (!zx_ui.bundle) {
    return -1;
  }
  // Animations and ready tasks run at display cadence even when their last
  // sample didn't change a pixel. Only idle application polling can wait.
  if (zx_ui.page.snapping || zx_ui_panning() || ui_work_pending() ||
      zx_ui.refresh_pending || zx_ui_wheel_waits() || zx_ui_wheel_glides()) {
    return 0;
  }
  int unknown = !proved && unchanged > QUIET_FRAMES ? QUIET_INTERVAL : 0;
  int delay = zx_frames_delay(&zx_ui.frames, zx_ui.bundle, zx_frame_clock(), unknown);
  if (zx_ui.editor_refresh_at) {
    int remaining = (int)fmax(0, ceil(zx_ui.editor_refresh_at - zx_frame_clock()));
    if (delay < 0 || remaining < delay) {
      delay = remaining;
    }
  }
  if (zx_ui.press_style_pending) {
    int remaining = (int)fmax(0, ceil(zx_ui.press_style_at - zx_frame_clock()));
    if (delay < 0 || remaining < delay) {
      delay = remaining;
    }
  }
  if (zx_ui_timers) {
    double timer = zx_ui_timers(zx_ui.runtime, 0);
    if (timer >= 0 && (delay < 0 || timer < delay)) {
      delay = (int)ceil(timer);
    }
  }
#ifndef ZX_NO_ASYNC
  return (int)zx_async_delay_ms(zx_ui.runtime, delay);
#else
  return delay;
#endif
}

int zx_ui_frame_delay(int unchanged) {
  return frame_delay(unchanged, 0);
}

int zx_ui_frame_deadline_delay(void) {
  return frame_delay(0, 1);
}

/* Runs the tasks and timers that are due. Returns whether there were any. */
static int run_work(ZxRuntime *r) {
  int ran = 0;
#ifndef ZX_NO_ASYNC
  double tasks = zx_ui.frame_timing ? zx_frame_clock() : 0;
  ran = zx_async_step(r, ZX_FRAME_TASK_LIMIT);
  slow_phase("async", tasks);
#endif
  double timers = zx_ui.frame_timing ? zx_frame_clock() : 0;
  int fired = run_timers(r);
  slow_phase("timers", timers);
  return fired || ran;
}

static uint64_t scroll_places(void) {
  uint64_t places = 0;
  for (const ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    places = (places * 31 + (unsigned)box->x) * 31 + (unsigned)box->y;
  }
  return places;
}

/* Runs the work for a page that tells of its changes. Returns whether the work asked
 * for something else that takes a new layout. */
static int run_told_work(void) {
  const ZxValue *styles = &zx_ui.runtime->styles;
  uint64_t places = scroll_places();
  run_work(zx_ui.runtime);
  return zx_ui.pending_focus || places != scroll_places() ||
         (styles->type == ZX_ARRAY && zx_ui.stylesheet_count < styles->heap->length);
}

static int advance(double time, int moved) {
  if (zx_ui.page.active) {
    int result = zx_ui_page_frame(time);
    if (result >= 0) {
      return result;
    }
  }
  /* Frame callbacks publish the transition types they saw; the root keeps
   * the collected list alive across the rebuild that follows. */
  ZxFrameRequests asked;
  /* A page that tells of its changes is asked after the work. Any other page may have
   * been changed by it. */
  int tells = zx_frames_tell(&zx_ui.frames, zx_ui.bundle);
  int asks = tells && run_told_work();
  ZxRoots types_root = {zx_ui.runtime->roots, &asked.types, 2};
  zx_ui.runtime->roots = &types_root;
  double callbacks = zx_ui.frame_timing ? zx_frame_clock() : 0;
  int changed = zx_frames_call_with_types(&zx_ui.frames, zx_ui.bundle, zx_ui.runtime,
                                          zx_ui.events, time, &asked);
  slow_phase("callbacks", callbacks);
  if (asks || (!tells && run_work(zx_ui.runtime))) {
    if (zx_ui.frame_timing) {
      zx_ui_frame_span("request-work", callbacks);
    }
    changed = ZX_FRAME_REBUILD;
  }
  if (zx_ui.refresh_pending) {
    if (zx_ui.frame_timing) {
      zx_ui_frame_span("request-refresh", callbacks);
    }
    zx_ui.refresh_pending = 0;
    changed = ZX_FRAME_REBUILD;
  }
  int rebuild =
      changed == ZX_FRAME_REBUILD ||
      (zx_ui.editor_refresh_at && zx_frame_clock() >= zx_ui.editor_refresh_at);
  zx_ui_scroll_asked(rebuild || changed == ZX_FRAME_LAYOUT);
  if (rebuild) {
    zx_ui_view_transition_begin(asked.types);
    zx_ui_update_frame(time, 1);
    /* Only transition handlers or work queued during reconciliation need a
     * second tree. Ordinary frame updates have already been published. */
    int transition = zx_ui_view_transition_end(asked.types);
    if (transition || zx_ui.refresh_pending) {
      zx_ui.refresh_pending = 0;
      zx_ui_update();
    }
    zx_ui.runtime->roots = types_root.parent;
    return ZX_UI_CHANGED;
  }
  if (changed == ZX_FRAME_IDLE && asked.prepare.type == ZX_FUNCTION &&
      zx_ui_build_ahead(asked.prepare, time)) {
    zx_ui.runtime->roots = types_root.parent;
    return ZX_UI_CHANGED;
  }
  zx_ui.runtime->roots = types_root.parent;
  double sample = zx_ui.frame_timing ? zx_frame_clock() : 0;
  int motion = zx_ui_motion_sample(time);
  if (motion && zx_ui.frame_timing) {
    zx_ui_frame_span("request-motion", sample);
  }
  if (motion || changed == ZX_FRAME_LAYOUT) {
    zx_ui_update_frame(time, 0);
    return ZX_UI_CHANGED;
  }
  if (changed == ZX_FRAME_SCROLL) {
    return zx_ui_present_scroll_frame();
  }
  if (changed == ZX_FRAME_PAINT) {
    zx_ui.paint_at = time;
    zx_ui_redraw();
    return ZX_UI_PIXELS;
  }
  /* Keep room for the next UI rebuild. Only collect early on a quiet frame,
   * after handling input and animations. Pan and wheel work runs before
   * advance, including the final frame that clears the motion flag.
   * A release can publish pixels before its follow-up work is ready.
   * Leave one quiet polling interval for that work and another touch.
   * Only opportunistic collection waits. Allocation limits still apply. */
  ZxRuntime *r = zx_ui.runtime;
  size_t limit = r->next_collection_bytes;
  /* A quiet frame also has the time for all that a collection has yet to free. */
  int collect = limit && (r->sweep.active || r->allocation_bytes >= limit - limit / 5);
  if ((collect || zx_ui_idle) && !zx_ui.pointer.down &&
      (!zx_ui.pointer_at || time - zx_ui.pointer_at >= QUIET_INTERVAL) &&
      !zx_ui.pointer.capture && !zx_ui.page.active && moved == ZX_UI_UNCHANGED &&
      !zx_ui_panning() && !zx_ui_wheel_waits() && !zx_ui_wheel_glides() &&
      !ui_work_pending() && !(zx_ui_input_waiting && zx_ui_input_waiting())) {
    if (collect) {
      double collection = zx_ui.frame_timing ? zx_frame_clock() : 0;
      if (r->sweep.active) {
        zx_collect_rest(r);
      } else {
        zx_collect(r);
      }
      slow_phase("collection", collection);
    } else if (!zx_ui.hidden && !zx_ui.preparing && zx_ui.scrolling.first) {
      zx_ui_idle();
    }
  }
  return ZX_UI_UNCHANGED;
}

int zx_ui_frame(double time) {
  if (!zx_ui.bundle) {
    return ZX_UI_UNCHANGED;
  }
  zx_ui.frame_time = zx_ui.scene_time = time;
  zx_ui_wheel_glide(time);
  int turned = zx_ui_wheel_show(), glided = zx_ui_pan_frame(time);
  int moved = turned == ZX_UI_CHANGED || !glided ? turned : glided;
  int changed = advance(time, moved);
  if (zx_ui.press_style_pending && time >= zx_ui.press_style_at) {
    zx_ui.press_style_pending = 0;
    if (zx_ui.pointer.down && zx_ui.pointer.capture &&
        zx_ui.press_style_revision == zx_ui_update_count()) {
      zx_ui_update_pointer();
      return ZX_UI_CHANGED;
    }
  }
  return changed == ZX_UI_CHANGED || !moved ? changed : moved;
}

void zx_ui_close(void) {
#ifdef ZX_UI_STOPS_THREADS
  zx_before_exit = NULL;
#endif
  zx_ui_pinch_reconcile(zx_ui_pinch_handler(), 1);
  text_layout_clear_cache();
  platform_close();
  if (zx_ui_font_face && zx_ui_is_site()) {
    zx_ui_font_face(NULL, NULL);
  }
  select_dispose(&zx_ui.dropdown);
  choice_dispose(&zx_ui.choices);
  range_dispose(&zx_ui.ranges);
  field_dispose(&zx_ui.fields);
  ui_popover_dispose(&zx_ui.popovers);
  ui_dialog_dispose(&zx_ui.dialogs);
  zx_ui.page = (PageGesture){0};
  zx_ui.press_style_pending = 0;
  ui_pointer_dispose(&zx_ui.pointer);
  zx_ui_scroll_pending(0);
  zx_ui_wheel_cancel();
  zx_ui_pan_dispose();
  ui_scroll_dispose(&zx_ui.scrolling);
  zx_frames_dispose(&zx_ui.frames);
  zx_ui_motion_dispose();
  zx_ui_ahead_dispose();
  css_reset();
  for (size_t i = 0; i < site_count; i++) {
    free((char *)site_files[i].path);
  }
  free(site_files);
  site_files = NULL;
  site_count = 0;
  zx_ui.stylesheet_count = 0;
  zx_ui_input_focus(-1);
  zx_ui_tree_clear();
  zx_ui_tree_release();
  bundle_layout_release_positions();
  zx_css_storage_clear(1);
  if (zx_ui.bundle && zx_ui.bundle->scene.room.grow) {
    zx_ui_release(zx_ui.bundle, sizeof *zx_ui.bundle);
  } else {
    free(zx_ui.bundle);
  }
  zx_ui.bundle = NULL;
  zx_ui.runtime->viewport = NULL;
  zx_ui.runtime->hold_motion = NULL;
  zx_ui.runtime->monitor_bounds = NULL;
  zx_ui.runtime->window_bounds = NULL;
  zx_ui.runtime->bounds = NULL;
  zx_ui.runtime->dropped = NULL;
  zx_ui.runtime->focus = NULL;
  zx_ui.runtime->wake = NULL;
  zx_ui.runtime->window_close = NULL;
  for (int i = 0; i <= APP_PANELS; i++) {
    free(zx_ui.window_inputs[i].id);
  }
  free(zx_ui.pending_focus);
  zx_ui.pending_focus = NULL;
  zx_ui.pending_caret = zx_ui.pending_caret_valid = zx_ui.pending_caret_token = 0;
  zx_ui.selection_valid = zx_ui.selection_anchor = zx_ui.selection_caret = 0;
  zx_ui.selection_request_token = 0;
  zx_ui.selection_asked = 0;
  ui_bounds_dispose(&zx_ui.measurements);
  zx_ui.paint_at = 0;
  zx_ui.page_preloads = NULL;
  zx_ui.runtime = NULL;
  free(zx_ui.paste_target);
  zx_ui.paste_target = NULL;
  free(zx_ui.editor_display);
  free(zx_ui.editor_runs);
  free(zx_ui.editor_compose);
  zx_ui.editor_runs = NULL;
  zx_ui.editor_display = NULL;
  zx_ui.editor_compose = NULL;
  free(zx_ui.document_id);
  zx_ui.document_id = NULL;
  zx_ui.document_paints = 0;
  zx_ui.scroll_y = zx_ui.scroll_max = zx_ui.viewport_w = zx_ui.viewport_h =
      zx_ui.reveal_focus = 0;
}

#if !defined(__ANDROID__) && !defined(ZX_EMBEDDED_VIEW)
void (*zx_ui_picture_drag)(void);

/* Polling and drawing can both move the window to a different display. */
static double display_tick(void) {
  return zx_ui.frame_interval > 0 ? zx_ui.frame_interval : 1000.0 / 60;
}

/* The frame after the one at AFTER, in step with the display. The compositor took
 * the UI's last picture at zx_ui.frame_phase and takes one every TICK; a frame right
 * after that has the whole interval to be drawn and presented before the next, so
 * each refresh shows one new picture, none two and none the old one again. Half an
 * interval of slack keeps a late frame or a shifted phase from adding a frame. A
 * display whose compositor says nothing keeps its own cadence. */
double zx_ui_display_frame(double after, double tick) {
  double phase = zx_ui.frame_phase;
  if (!(phase > 0)) {
    return after + tick;
  }
  return phase + (floor((after + tick / 2 - phase) / tick) + 1) * tick;
}

#ifdef _WIN32
/* Each size of a frame drag, laid out and drawn inside Windows' size loop. A size that
 * keeps the layout units still has new pixels to draw. */
static void live_resize(int width, int height) {
  if (width != zx_ui.viewport_w || height != zx_ui.viewport_h) {
    zx_ui_resize(width, height);
  } else {
    zx_ui_redraw();
  }
}
#endif

int zx_ui_run(ZxRuntime *r) {
  if (!zx_apps_listen(r)) {
    zx_error("could not activate the current installed application (already active or "
             "invalid)");
  }
  const char *timing = getenv("ZIRAN_FRAME_TIMING");
  zx_ui.frame_timing = timing && !strcmp(timing, "1");
  zx_ui_open(r);
  platform_poll_with(zx_apps_listener(r));
#ifdef ZX_UI_HANDS_OVER
  handover_opened();
#endif
#ifdef _WIN32
  platform_live_resize = live_resize;
#endif

  enum { KEY_BATCH_LIMIT = 8, KEY_BATCH_MS = 3 };

  int batch_keys = 0;
  double batch_deadline = 0;
  double next_frame = 0, last_frame = 0, last_wheel = 0;
  int quiet = 0;
  for (;;) {
    if (close_requested()) {
      break;
    }
    int x = 0, y = 0;
    unsigned long key = 0;
    int timeout = -1;
    if (zx_ui_frame_delay(quiet) >= 0) {
      /* A second wheel step can arrive during the batching interval. Wake
       * when it ends even if there is no further input before the tick. */
      double wake = zx_ui_wheel_waits()
                        ? fmin(next_frame, last_wheel + display_tick() / 2)
                        : next_frame;
      timeout = (int)fmax(0, fmin(QUIET_INTERVAL, ceil(wake - zx_frame_clock())));
    }
    int event = platform_poll(timeout, &x, &y, &key, NULL, 0);
#ifdef ZX_UI_HANDS_OVER
    if (handover_poll(r)) {
      break;
    }
#endif
    int service_change = zx_apps_dispatch(r);
    if (service_change) {
      zx_ui_update();
    }
    if (service_change || event) {
      /* Input presents synchronously in its handler, so the visible
         response never waits for a tick; zeroing the cadence here lets the
         motion tail (a transition's first step) resume right away instead
         of waiting out a full tick. Pointer motion and the wheel keep the
         cadence: they arrive in floods, and the tick paces their repaints. */
      if (quiet > QUIET_FRAMES || service_change ||
          (event & ~(PlatformMove | PlatformScroll))) {
        next_frame = 0;
      }
      /* The next frame may be planned for a timer that is due much later. */
      next_frame = fmin(next_frame, last_frame + display_tick());
      quiet = 0;
    }
    if (service_change == 2) {
      platform_raise_window();
    }
    if ((event & ~PlatformScroll) && zx_ui_wheel_waits()) {
      last_wheel = zx_frame_clock();
      zx_ui_wheel_show();
    }
    if (event & (PlatformPanelClose | PlatformPanelResize)) {
      PopoverState *p = &zx_ui.popovers;
      for (int i = 0; i < APP_PANELS; i++) {
        if (!key || key != p->panels[i].serial) {
          continue;
        }
        if (event & PlatformPanelResize) {
          p->panels[i].width = x;
          p->panels[i].height = y;
        } else {
          int at = ui_node_find(zx_ui.bundle, p->panels[i].id);
          if (at >= 0 && zx_ui.bundle->node[at].dismiss_event != 0xffff) {
            zx_call(r, zx_ui.events.heap->items[zx_ui.bundle->node[at].dismiss_event],
                    NULL, 0);
          }
        }
        zx_ui_update();
        break;
      }
    }
    if ((event & PlatformPictureClose) && zx_ui.bundle->scene.picture.box.w) {
      int at = ui_node_find(zx_ui.bundle, zx_ui.popovers.picture_id);
      if (at >= 0 && zx_ui.bundle->node[at].dismiss_event != 0xffff) {
        zx_call(r, zx_ui.events.heap->items[zx_ui.bundle->node[at].dismiss_event], NULL,
                0);
        zx_ui_update();
      }
    }
    if (event & PlatformQuit) {
      zx_ui.close_requested = 1;
    }
    if (close_requested()) {
      break;
    }
    if (event & PlatformWindowState) {
      /* Focus alone wakes the frame handlers but changes no layout. */
      if ((zx_ui.window_state & PlatformStateFocused) && !(x & PlatformStateFocused)) {
        zx_ui_wheel_cancel();
      }
      int changed = (zx_ui.window_state ^ x) & ~PlatformStateFocused;
      zx_ui.window_state = x;
      if (changed) {
        zx_ui_update();
      }
    }
    if (event & PlatformResize) {
      zx_ui_resize(x, y);
    }
    if (event & PlatformMedia) {
      ui_media();
      zx_ui_update();
    }
    if ((event & PlatformVisibility) && r->window_state) {
      r->window_state(r, x ? "background" : "active");
    }
    if (event & PlatformExpose) {
      zx_ui_redraw();
    }
    if (event & PlatformKey) {
      if (!batch_keys) {
        batch_deadline = zx_frame_clock() + KEY_BATCH_MS;
      }
      batch_keys++;
      if (y != -1 || zx_ui_route_key((unsigned)x)) {
        zx_ui_key(key, platform_text_input());
      }
    }
    if (event & PlatformScroll) {
      zx_ui_wheel_turn(x, y, key == 1, platform_event_time());
    }
    if (event & PlatformClick) {
      zx_ui_press_time(platform_event_time());
      zx_ui_press(x, y, "mouse");
      if (zx_ui_picture_drag && zx_ui.popovers.picture_handle &&
          zx_ui.pointer.capture &&
          app_clip_contains(zx_ui.bundle->scene.picture.box, x, y) &&
          !strcmp(zx_ui.popovers.picture_handle, zx_ui.pointer.capture)) {
        zx_ui_picture_drag();
      }
    }
    if (event & PlatformMiddlePress) {
      zx_ui_middle_press(x, y);
    }
    if (event & PlatformMiddleRelease) {
      zx_ui_middle_release(x, y);
    }
    if (event & PlatformSecondary) {
      zx_ui_context_menu(x, y);
    }
    if (event & PlatformMove) {
      zx_ui_pointer_move(x, y);
    }
    if (event & PlatformRelease) {
      zx_ui_pointer_up(x, y, 0);
    }
    if (event & PlatformLeave) {
      zx_ui_pointer_leave();
    }
    if (event & PlatformPaste) {
      if (zx_ui.focused_input && zx_ui.paste_target &&
          !strcmp(zx_ui.focused_input, zx_ui.paste_target)) {
        if (*platform_clipboard_text()) {
          zx_ui_input_insert(platform_clipboard_text());
        }
        zx_ui_update();
      }
      free(zx_ui.paste_target);
      zx_ui.paste_target = NULL;
    }
    if (event & PlatformCompose) {
      /* The editor draws the composition during capture; schedule the
         refresh the next frame needs. */
      zx_ui_update();
    }
    double now = zx_frame_clock();
    /* A wheel step can arrive just after a tick. Present it while idle
     * instead of waiting a full tick before starting the layout. Keep
     * bursts batched and leave the animation and timer cadence alone. */
    if (now < next_frame && zx_ui_wheel_waits() &&
        now - last_wheel >= display_tick() / 2) {
      last_wheel = now;
      zx_ui_wheel_show();
      now = zx_frame_clock();
    }
    if (now >= next_frame && zx_ui_frame_delay(quiet) >= 0) {
      /* A slow frame can leave several keys queued. Dispatch them in order
       * through the normal poll path before sampling again. Bound the delay
       * so continuous input cannot starve frames or timers. */
      if ((event & PlatformKey) && batch_keys < KEY_BATCH_LIMIT &&
          now < batch_deadline && platform_key_pending()) {
        continue;
      }
      if (zx_ui_wheel_waits()) {
        last_wheel = now;
      }
      if (zx_ui_frame(now)) {
        quiet = 0;
      } else if (quiet <= QUIET_FRAMES) {
        quiet++;
      }
      int delay = zx_ui_frame_delay(quiet);
      double interval = delay > 0 ? delay : display_tick();
      last_frame = now;
      /* Keep cadence across timer rounding, skipping missed frames. */
      if (!next_frame || now - next_frame >= interval) {
        next_frame = now;
      }
      next_frame =
          delay > 0 ? next_frame + interval : zx_ui_display_frame(next_frame, interval);
    }
    batch_keys = 0;
  }
  platform_poll_with(-1);
#ifdef ZX_UI_HANDS_OVER
  handover_close();
#endif
  zx_ui_close();
  return 0;
}
#endif
