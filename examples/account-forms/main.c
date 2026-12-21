#include <zx.h>

#define REACT(name) zx_import("ziran/react", #name)

Value zx_view(void) {
  Value content = zx_call(zx_import("./main.tsx", "Screen"));
  return zx_call(
      REACT(createElement), "window",
      zx_props("title", "Account forms cookbook", "w", 1000, "h", 820, "bg", "#edf1f4"),
      content);
}
