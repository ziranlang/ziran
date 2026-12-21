#include <zx.h>

#define REACT(name) zx_import("ziran/react", #name)

Value zx_view(void) {
  Value content = zx_call(REACT(createRoot), zx_import("./main.tsx", "Guide"));
  return zx_call(REACT(createElement), "window",
                 zx_props("title", "Field guide", "w", 393, "h", 745), content);
}
