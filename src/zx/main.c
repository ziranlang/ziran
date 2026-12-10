#include "runtime.h"
#ifdef ZIRAN_POSIX_RUNNER
#include "runner.h"
#endif
#include <unistd.h>
void zx_host_prepare(ZxRuntime *);
#ifdef ZIRAN_UI
int zx_ui_run(ZxRuntime *);
void zx_data_prepare(ZxRuntime *);
void x11_images_prepare(void);
void x11_svg_prepare(void);
void x11_scene3d_prepare(void);
void x11_avif_prepare(void);
#endif
int main(int argc, char **argv) {
  ZxRuntime runtime = {0};
#ifdef ZIRAN_POSIX_RUNNER
  RunProviders providers = zx_run_image_load(&runtime, argc, argv);
#else
  if (argc != 2) {
    zx_error("usage: ziran-run app.zx");
  }
  zx_load_file(&runtime, argv[1]);
#endif
  zx_host_prepare(&runtime);
#ifdef ZIRAN_POSIX_RUNNER
  zx_run_providers_prepare(&runtime, providers);
#endif
#ifdef ZIRAN_PREPARE_SERVICES
  ZIRAN_PREPARE_SERVICES(&runtime, NULL);
#endif
#ifdef ZIRAN_UI
  zx_data_prepare(&runtime);
#ifndef ZIRAN_NO_IMAGES
  x11_images_prepare();
#endif
#ifndef ZIRAN_NO_SVG
  x11_svg_prepare();
#endif
#ifndef ZIRAN_NO_SCENE3D
  x11_scene3d_prepare();
#endif
#ifndef ZIRAN_NO_AVIF
  x11_avif_prepare();
#endif
#endif
  zx_start(&runtime);
#ifdef ZIRAN_UI
  zx_ui_run(&runtime);
#else
  while (zx_async_pending(&runtime)) {
    if (!zx_async_pump(&runtime)) {
      usleep(20000);
    }
  }
#endif
  zx_dispose(&runtime);
#ifdef ZIRAN_POSIX_RUNNER
  zx_run_providers_dispose(providers);
#endif
  return 0;
}
