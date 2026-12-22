#include <zx.h>

#define REACT(name) zx_import("../../modules/react", #name)
#define element(tag, props, children)                                                  \
  zx_call(REACT(createElement), tag, props, children)

static double count(Value state) {
  return zx_number(zx_get(state, 0));
}

static void increment(Value state) {
  zx_call(zx_get(state, 1), count(state) + 1);
}

static Value counter(int start) {
  Value state = zx_call(REACT(useState), start);
  Value label = element("p", zx_object(), zx_list("Count: ", count(state)));
  Value button =
      element("button", zx_props("onClick", zx_bind(increment, state)), "+1");
  return element("div", zx_props("padding", 16), zx_list(label, button));
}

static Value counters(void) {
  Value first = counter(0);
  Value second = counter(10);
  return element("main", zx_props("padding", 16, "color", "#fff"),
                 zx_list(element("h1", zx_object(), "Counters"), first, second));
}

Value zx_view(void) {
  return element("window",
                 zx_props("title", "Counters", "w", 400, "h", 240, "bg", "#101010"),
                 zx_call(REACT(createRoot), counters));
}
