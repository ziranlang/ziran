#include <zx.h>

#define REACT(name) zx_import("../../modules/react", #name)

Value zx_view(void) {
  Value content = zx_call(zx_import("./main.tsx", "Screen"));
  return zx_call(REACT(createElement), "window",
                 zx_props("title", "CUI Sampling Console", "w", 640, "h", 480, "style",
                          "margin:0"),
                 content);
}
