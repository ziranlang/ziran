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

static Value vote(const char *name, const char *color, Value state) {
  Value style = zx_join("padding:12px;margin:4px;background:", color,
                        ";color:white;border:0;border-radius:9px;font:inherit");
  return element("button",
                 zx_props("style", style, "onClick", zx_bind(increment, state)),
                 zx_list(name, " · ", count(state)));
}

static Value poll(void) {
  Value tea = zx_call(REACT(useState), 0);
  Value coffee = zx_call(REACT(useState), 0);
  double total = count(tea) + count(coffee);
  int percent = total ? (int)(100 * count(tea) / total + 0.5) : 50;
  Value fill = zx_join("background:#148268;width:", zx_text(percent), "%");
  Value bar = element(
      "div",
      zx_props("style", "display:flex;height:14px;border-radius:7px;overflow:hidden;"
                        "background:#c66a37;margin:24px auto;max-width:360px"),
      element("div", zx_props("style", fill), zx_array()));
  return element(
      "section",
      zx_props("style", "padding:32px 18px;text-align:center;background:#fff;"
                        "color:#142f29;font:18px system-ui"),
      zx_list(element("h2", zx_object(), "Tea or coffee?"), bar,
              vote("Tea", "#106b55", tea), vote("Coffee", "#974219", coffee)));
}

Value zx_view(void) {
  Value root = zx_call(REACT(createRoot), poll);
  return element("window", zx_props("title", "Morning poll", "w", 520, "h", 260), root);
}
