#include "zx/runtime.h"

void zx_data_prepare(ZxRuntime *);
void x11_images_prepare(void);
void x11_svg_prepare(void);
void x11_scene3d_prepare(void);
void x11_avif_prepare(void);

void zx_view_prepare(ZxRuntime *runtime) {
  zx_data_prepare(runtime);
  x11_images_prepare();
  x11_svg_prepare();
  x11_scene3d_prepare();
  x11_avif_prepare();
}
