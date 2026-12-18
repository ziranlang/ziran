#include "zx/runtime.h"

/* The runner's graphical host. On Windows the UI sources link into the
 * runner itself, so preparing the view also wires the SQLite-backed scalar
 * data host. Images, SVG and 3D have no providers yet either:
 * a view that asks for them fails at capture, not with a silent blank. */
void zx_data_prepare(ZxRuntime *runtime);

void zx_view_prepare(ZxRuntime *runtime) {
  zx_data_prepare(runtime);
}
