#include <zx.h>

#define REACT(name) zx_import("ziran/react", #name)

Value zx_view(void) {
  Value content = zx_call(zx_import("./main.tsx", "Screen"));
  return zx_call(
      REACT(createElement), "window",
      zx_props("title", "HTML controls", "w", 820, "h", 1000, "bg", "#f2f5f7"),
      content);
}
