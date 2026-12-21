#include <zx.h>

Value zx_view(void) {
  Value content = zx_call(zx_import("ziran/react", "createRoot"),
                          zx_import("./showcase.tsx", "Showcase"));
  return zx_call(zx_import("ziran/react", "createElement"), "window",
                 zx_props("title", "Material UI", "w", 800, "h", 840), content);
}
