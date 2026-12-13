#include <ziran_value.h>

#define REACT(name) zxv_import("../../modules/react", #name)
#define element(tag, props, children)                                                  \
  zxv_call3(REACT(createElement), zxv_string(tag), props, children)

static zx_value increment(zx_value state, zx_value args) {
  double count = zxv_as_number(zxv_get(state, zxv_number(0)));
  return zxv_call1(zxv_get(state, zxv_number(1)), zxv_number(count + 1));
}

static zx_value vote(zx_value name, zx_value color, zx_value state) {
  zx_value style = zxv_concat(zxv_string("padding:12px;margin:4px;background:"), color);
  style = zxv_concat(
      style, zxv_string(";color:white;border:0;border-radius:9px;font:inherit"));
  return element("button",
                 zxv_record("style", style, "onClick", zxv_bind(increment, state)),
                 zxv_list(name, zxv_string(" · "), zxv_get(state, zxv_number(0))));
}

static zx_value poll(zx_value context, zx_value args) {
  zx_value tea = zxv_call1(REACT(useState), zxv_number(0));
  zx_value coffee = zxv_call1(REACT(useState), zxv_number(0));
  double teas = zxv_as_number(zxv_get(tea, zxv_number(0)));
  double total = teas + zxv_as_number(zxv_get(coffee, zxv_number(0)));
  int percent = total ? (int)(100 * teas / total + 0.5) : 50;
  zx_value width = zxv_concat(zxv_to_string(zxv_number(percent)), zxv_string("%"));
  zx_value fill = zxv_concat(zxv_string("background:#148268;width:"), width);
  zx_value bar = element(
      "div",
      zxv_record(
          "style",
          zxv_string("display:flex;height:14px;border-radius:7px;overflow:hidden;"
                     "background:#c66a37;margin:24px auto;max-width:360px")),
      element("div", zxv_record("style", fill), zxv_array()));
  return element(
      "section",
      zxv_record("style", zxv_string("padding:32px "
                                     "18px;text-align:center;background:#fff;color:#"
                                     "142f29;font:18px system-ui")),
      zxv_list(element("h2", zxv_object(), zxv_string("Tea or coffee?")), bar,
               vote(zxv_string("Tea"), zxv_string("#106b55"), tea),
               vote(zxv_string("Coffee"), zxv_string("#974219"), coffee)));
}

zx_value zx_view(void) {
  zx_value root = zxv_call1(REACT(createRoot), zxv_bind(poll, zxv_undefined()));
  return element("window",
                 zxv_record("title", zxv_string("Morning poll"), "w", zxv_number(520),
                            "h", zxv_number(260)),
                 root);
}
