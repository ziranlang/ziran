#include "zx/runtime.h"

/* The runner's graphical host. On Windows the UI sources link into the
 * runner itself, so preparing the view also wires the SQLite-backed scalar
 * data host plus the image providers: WIC rasters and Direct2D-rasterized
 * SVG (images.c). 3D has no provider yet: a view that asks for it fails at
 * capture, not with a silent blank. */
void zx_data_prepare(ZxRuntime *runtime);
int windows_images_prepare(void);
void zx_ui_prepare(ZxRuntime *runtime);
void zx_ui_timers_install(ZxRuntime *runtime);

void zx_view_prepare(ZxRuntime *runtime) {
  zx_ui_prepare(runtime);
  zx_ui_timers_install(runtime);
  zx_data_prepare(runtime);
  windows_images_prepare();
}
