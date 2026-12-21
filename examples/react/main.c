#include <zx.h>

#define REACT(name) zx_import("ziran/react", #name)

Value zx_view(void) {
  Value content =
      zx_call(REACT(createElement), "main", zx_props("className", "mui brew"),
              zx_call(REACT(createRoot), zx_import("./main.tsx", "App")));
  return zx_call(REACT(createElement), "window",
                 zx_props("title", "Coffee or tea?", "w", 420, "h", 570), content);
}
