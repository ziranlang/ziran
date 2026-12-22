#include "zx/runtime.h"
#include "fonts.h"
#include "zx/ui/internal.h"

/* The runner's graphical host. On Windows the UI sources link into the
 * runner itself, so preparing the view also wires the SQLite-backed scalar
 * data host plus the image providers: WIC rasters and Direct2D-rasterized
 * SVG (images.c). 3D has no provider yet: a view that asks for it fails at
 * capture, not with a silent blank. */
void zx_data_prepare(ZxRuntime *runtime);
int windows_images_prepare(void);
void zx_ui_prepare(ZxRuntime *runtime);
void zx_ui_timers_install(ZxRuntime *runtime);

/* The fonts a packed website names in @font-face. */
static void site_font(const char *family, const CssResource *resource) {
  if (!resource) {
    windows_fonts_remove();
  } else if (!windows_fonts_add(family, resource->bytes, resource->length)) {
    zx_error("cannot load packaged font %s", resource->path);
  }
}

void zx_view_prepare(ZxRuntime *runtime) {
  zx_ui_prepare(runtime);
  zx_ui_timers_install(runtime);
  zx_data_prepare(runtime);
  zx_ui_font_face = site_font;
  windows_images_prepare();
}
