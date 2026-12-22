/* Standalone host. Embedded applications and sidecars supply their own host. */
#include "runtime.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
extern const unsigned char zx_image[];
extern const uint64_t zx_image_size;
void zx_native_bind(ZxRuntime *);
void zx_host_prepare(ZxRuntime *);

static void write_stdout(void *host, const char *text, size_t length) {
  (void)host;
  fwrite(text, 1, length, stdout);
}
#ifdef ZIRAN_APP_UI
int zx_ui_run(ZxRuntime *);
void zx_ui_prepare(ZxRuntime *);
void zx_ui_timers_install(ZxRuntime *);
void zx_data_prepare(ZxRuntime *);

static void write_stderr(void *host, const char *text, size_t length) {
  (void)host;
  fwrite(text, 1, length, stderr);
}
int main(int argc, char **argv) {
  int request = argc == 3 && !strcmp(argv[1], "--installed-app-request");
#else
int main(void) {
#endif
  ZxRuntime r = {0};
  zx_load(&r, zx_image, zx_image_size);
  zx_host_prepare(&r);
  r.write = write_stdout;
#ifdef ZIRAN_PREPARE_SERVICES
  ZIRAN_PREPARE_SERVICES(&r, NULL);
#endif
  zx_native_bind(&r);
#ifdef ZIRAN_APP_UI
  zx_ui_prepare(&r);
  zx_ui_timers_install(&r);
  if (!zx_apps_prepare_ui(&r, request ? argv[0] : NULL, request ? argv[2] : NULL)) {
    zx_error("could not activate the current installed application");
  }
  zx_data_prepare(&r);
  if (request) {
    r.write = write_stderr;
    zx_initialize(&r);
    int result = zx_apps_run_request(&r);
    zx_dispose(&r);
    return result;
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
  zx_start(&r);
#ifdef ZIRAN_APP_UI
  zx_ui_run(&r);
#else
  while (zx_async_pending(&r)) {
    if (!zx_async_pump(&r)) {
      usleep(zx_async_wait_us(&r));
    }
  }
#endif
  zx_dispose(&r);
  return 0;
}
