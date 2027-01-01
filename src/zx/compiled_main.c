/* Standalone host. Embedded applications and sidecars supply their own host. */
#include "runtime.h"
#include "image.h"
#ifdef ZIRAN_HTML_PROVIDER
#include "native_abi.h"
int zx_provider_abi_v1(const uint32_t *, size_t);
void zx_html_prepare(ZxRuntime *);
double zx_html_timers(ZxRuntime *, int);
#else
#include "html_missing.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
extern const unsigned char zx_image[];
extern const uint64_t zx_image_size;
void zx_native_bind(ZxRuntime *);
void zx_host_prepare(ZxRuntime *);
#ifdef _WIN32
void zx_windows_error_log(void);
#endif

#ifdef ZIRAN_UI_HOST
extern double (*zx_ui_timers)(ZxRuntime *, int run);
void zx_ui_timers_install(ZxRuntime *);
#else
/* The window host brings the timers. Without it they belong to this program. */
double (*zx_ui_timers)(ZxRuntime *, int run);
#include "zx/ui/timers.c"
#endif

#if defined(ZIRAN_APP_UI) || defined(ZIRAN_APP_DATA)
void zx_data_prepare(ZxRuntime *);
#endif

#ifdef ZIRAN_APP_UI
int zx_ui_run(ZxRuntime *);
void zx_ui_take_over(ZxRuntime *);
void zx_ui_prepare(ZxRuntime *);

static void write_stderr(void *host, const char *text, size_t length) {
  (void)host;
  fwrite(text, 1, length, stderr);
}
#else
#ifndef ZIRAN_HTML_PROVIDER
static ZxValue fetch_missing(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR,
                 "fetch isn't available in native programs yet. Use the HTTP module: "
                 "import { start, poll } from \"ziran/http/text\"");
  return zx_void();
}

static void globals_install(ZxRuntime *r) {
  zx_ui_timers_install(r);
  ZxValue document = zx_call(r, r->builtins[ZX_BUILTIN_DOCUMENT], NULL, 0);
  ZxValue live[] = {zx_get(r, document, zx_utf8(r, "defaultView")), zx_void(),
                    zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  live[1] = zx_utf8(r, "fetch");
  live[2] = zx_native_closure(r, fetch_missing, NULL, 0);
  zx_set(r, live[0], live[1], live[2]);
  r->roots = roots.parent;
}

#endif
/* A program without a window ends when no task and no timer is left. */
static void drain(ZxRuntime *r) {
  for (;;) {
    int pending = zx_async_pending(r);
    if (pending && zx_async_pump(r)) {
      continue;
    }
    double timer = zx_ui_timers(r, 1);
    if (timer == 0) {
      continue;
    }
    if (timer < 0 && (!pending || zx_async_stuck(r))) {
      zx_async_check_root(r);
      return;
    }
    /* Sleep until something is due. Only host work has to be asked again. */
    double wait = zx_async_delay_ms(r, timer);
    if (pending && (wait < 0 || (wait > 20 && zx_async_ready(r)))) {
      wait = 20;
    }
    usleep(wait < 1000000 ? (unsigned)(wait * 1000 + 1) : 1000000000);
  }
}
#endif

#ifdef ZIRAN_APP_UI
int main(int argc, char **argv) {
  int request = argc == 3 && !strcmp(argv[1], "--installed-app-request");
#else
int main(void) {
#endif
#ifdef _WIN32
  zx_windows_error_log();
#endif
  ZxRuntime r = {0};
  /* The linker keeps the compiled image immutable through disposal.
   * Load initializers now. Native and interpreted entries both request
   * checked function bodies on first use, so cold code can stay encoded. */
  zx_load_resident(&r, zx_image, zx_image_size, NULL);
  zx_host_prepare(&r);
  /* Leave ordinary stdout with the runtime so explicit flushes and write
   * failures reach the stream. Installed app requests redirect below. */
#ifdef ZIRAN_PREPARE_SERVICES
  ZIRAN_PREPARE_SERVICES(&r, NULL);
#endif
  zx_native_bind(&r);
#ifdef ZIRAN_HTML_PROVIDER
  if (!zx_provider_abi_v1(zx_native_layout, sizeof zx_native_layout)) {
    zx_error("HTML provider does not match the native runtime ABI");
  }
  zx_html_prepare(&r);
  zx_ui_timers = zx_html_timers;
#else
  zx_register_native(&r, "html.document", html_missing);
#endif
#ifdef ZIRAN_APP_UI
  zx_ui_prepare(&r);
  zx_ui_timers_install(&r);
  if (!zx_apps_prepare_ui(&r, request ? argv[0] : NULL, request ? argv[2] : NULL)) {
    zx_error("could not activate the current installed application");
  }
#endif
#if defined(ZIRAN_APP_UI) || defined(ZIRAN_APP_DATA)
  zx_data_prepare(&r);
#endif
#ifdef ZIRAN_APP_UI
  if (request) {
    r.write = write_stderr;
    zx_initialize(&r);
    int result = zx_apps_run_request(&r);
    zx_dispose(&r);
    return result;
  }
#endif
#if !defined(ZIRAN_APP_UI) && !defined(ZIRAN_HTML_PROVIDER)
  globals_install(&r);
#endif
#if defined(_WIN32) && defined(ZIRAN_APP_UI)
  /* Compiled windows link the image host directly, without the ZX runner. */
  int windows_images_prepare(void);
  if (!windows_images_prepare()) {
    zx_error("cannot initialize Windows image providers");
  }
#endif
#ifdef ZIRAN_APP_IMAGES
  void x11_images_prepare(void);
  x11_images_prepare();
#endif
#ifdef ZIRAN_APP_SVG
  void x11_svg_prepare(void);
  x11_svg_prepare();
#endif
#ifdef ZIRAN_APP_3D
  void x11_scene3d_prepare(void);
  x11_scene3d_prepare();
#endif
#ifdef ZIRAN_APP_AVIF
  void x11_avif_prepare(void);
  x11_avif_prepare();
#endif
#ifdef ZIRAN_APP_UI
#if defined(ZIRAN_APP_ID) && !defined(_WIN32)
  /* As `ziran run` does: the process, the app and an icon of its own. */
  char app[sizeof ZIRAN_APP_ID + 32];
  snprintf(app, sizeof app, "%ld\n%s\n", (long)getpid(), ZIRAN_APP_ID);
  setenv("ZIRAN_RUN_APP", app, 1);
#endif
  zx_ui_take_over(&r);
#endif
  zx_start(&r);
#ifdef ZIRAN_APP_UI
  zx_ui_run(&r);
#else
  drain(&r);
  if (zx_promise_rejected(r.root)) {
    zx_throw(&r, zx_promise_value(r.root));
  }
#endif
  int status = r.exit_status;
  zx_dispose(&r);
  return status;
}
