#include <zx.h>

#define REACT(name) zx_import("../../modules/react", #name)

Value zx_view(void) {
  Value content = zx_call(zx_import("./main.tsx", "Screen"));
  return zx_call(REACT(createElement), "window",
                 zx_props("title", "Material UI", "w", 960, "h", 800, "bg", "#fafafa"),
                 content);
}
