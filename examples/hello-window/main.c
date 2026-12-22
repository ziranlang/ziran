#include <zx.h>

Value zx_view(void) {
  return zx_element(
      "window", zx_props("title", "hello", "w", 320, "h", 200, "bg", "#101010"),
      zx_list(zx_element("div", zx_props("padding", 20),
                         zx_list(zx_element("h1", zx_props("color", "#fff"),
                                            zx_list("hello world"))))));
}
