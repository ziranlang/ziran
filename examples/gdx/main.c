#include <zx.h>

#define REACT(name) zx_import("ziran/react", #name)

Value zx_view(void) {
  Value content = zx_call(zx_import("./main.tsx", "Screen"));
  return zx_call(REACT(createElement), "window",
                 zx_props("title", "Petal Catch", "w", 400, "h", 600, "bg", "#102c29",
                          "onCloseRequest", zx_import("./main.tsx", "closeGame")),
                 content);
}
