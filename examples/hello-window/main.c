#include <zx.h>

#define element(tag, props, children)                                                  \
  zx_call(zx_import("ziran/react", "createElement"), tag, props, children)

Value zx_view(void) {
  Value heading = element("h1", zx_props("color", "#fff"), "hello world");
  Value content = element("div", zx_props("padding", 20), heading);
  return element("window",
                 zx_props("title", "hello", "w", 320, "h", 200, "bg", "#101010"),
                 content);
}
