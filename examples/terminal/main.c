#include <zx.h>

#define REACT(name) zx_import("ziran/react", #name)

Value zx_view(void) {
  Value content = zx_call(REACT(createRoot), zx_import("./main.tsx", "Shell"));
  return zx_call(REACT(createElement), "window",
                 zx_props("title", "Shell", "w", 760, "h", 480), content);
}
