#include <zx.h>

#define REACT(name) zx_import("ziran/react", #name)
#define element(tag, props, children)                                                  \
  zx_call(REACT(createElement), tag, props, children)

static Value cell(const char *text) {
  return element("td", zx_props("bg", "#222", "color", "#fff"), text);
}

Value zx_view(void) {
  Value heading = element("h1", zx_props("color", "#fff"), "Elements");
  Value paragraph =
      element("p", zx_props("color", "#ccc"),
              zx_list("A ", element("strong", zx_object(), "paragraph"), " with ",
                      element("em", zx_object(), "inline"), " text and ",
                      element("a", zx_props("color", "#6cf"), "a link"), "."));
  Value list = element("ul", zx_object(),
                       zx_list(element("li", zx_props("color", "#ddd"), "one"),
                               element("li", zx_props("color", "#ddd"), "two")));
  Value table =
      element("table", zx_object(),
              zx_list(element("tr", zx_object(), zx_list(cell("A"), cell("B"))),
                      element("tr", zx_object(), zx_list(cell("C"), cell("D")))));
  Value content = element(
      "div", zx_props("padding", 16, "color", "#fff"),
      zx_list(heading, paragraph, element("hr", zx_object(), zx_array()), list, table,
              element("input", zx_props("value", "placeholder"), zx_array()),
              element("img", zx_props("width", 120, "height", 60), zx_array())));
  return element("window",
                 zx_props("title", "elements", "w", 360, "h", 360, "bg", "#1a1a1a"),
                 content);
}
