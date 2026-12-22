#include <zx.h>

static Value count_value(Value count) {
  return zx_get(count, "value");
}

static void increment(Value count) {
  zx_set(count, "value", zx_number(count_value(count)) + 1);
}

static Value counter(double start) {
  Value count = zx_signal(start);
  Value label = zx_element("p", zx_props("font-size", 16),
                           zx_list("count: ", zx_binding(count_value, count)));
  Value button = zx_element("button", zx_props("onClick", zx_bind(increment, count)),
                            zx_list("+1"));
  return zx_element("div", zx_props("padding", 16, "color", "#fff"),
                    zx_list(label, button));
}

Value zx_view(void) {
  return zx_element("window",
                    zx_props("title", "counter", "w", 220, "h", 140, "bg", "#101010"),
                    zx_list(counter(0)));
}
