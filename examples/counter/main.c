#include <zx.h>

#define REACT(name) zx_import("ziran/react", #name)
#define element(tag, props, children)                                                  \
  zx_call(REACT(createElement), tag, props, children)

static double count(Value state) {
  return zx_number(zx_get(state, 0));
}

static void increment(Value state) {
  zx_call(zx_get(state, 1), count(state) + 1);
}

static Value counter(void) {
  Value state = zx_call(REACT(useState), 0);
  Value label = element("p", zx_props("color", "#fff", "font-size", 16),
                        zx_list("count: ", count(state)));
  Value button =
      element("button", zx_props("onClick", zx_bind(increment, state)), "+1");
  return element("div", zx_props("padding", 16), zx_list(label, button));
}

Value zx_view(void) {
  return element("window",
                 zx_props("title", "counter", "w", 220, "h", 140, "bg", "#101010"),
                 zx_call(REACT(createRoot), counter));
}
