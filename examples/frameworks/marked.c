#include <zx.h>

#define REACT(name) zx_import("../../modules/react", #name)
#define MARKED(name) zx_import("../../modules/text/marked", #name)
#define element(tag, props, children)                                                  \
  zx_call(REACT(createElement), tag, props, children)

static const char sample[] = "# Field notes\n\n**Route** · ~~North~~ South";

static void toggle(Value state) {
  zx_call(zx_get(state, 1), zx_bool(!zx_truth(zx_get(state, 0))));
}

static void reset(Value setters) {
  zx_call(zx_get(setters, "source"), sample);
  zx_call(zx_get(setters, "mode"), zx_bool(0));
  zx_call(zx_get(setters, "gfm"), zx_bool(1));
}

static Value button(const char *id, const char *name, Value click) {
  const char *style = "background:#e0ece6;color:#18533f;border:0;border-radius:"
                      "7px;padding:10px 14px;font:600 14px system-ui";
  return element("button", zx_props("id", id, "style", style, "onClick", click), name);
}

static Value editor(void) {
  Value source = zx_call(REACT(useState), sample);
  Value mode = zx_call(REACT(useState), zx_bool(0));
  Value gfm = zx_call(REACT(useState), zx_bool(1));
  int isInline = zx_truth(zx_get(mode, 0));
  Value document = zx_get(zx_call(REACT(useState), MARKED(createDocument)), 0);
  Value parse = zx_get(document, isInline ? "parseInline" : "parse");
  Value html = zx_call(parse, zx_get(source, 0), zx_props("gfm", zx_get(gfm, 0)));
  Value setters = zx_props("source", zx_get(source, 1), "mode", zx_get(mode, 1), "gfm",
                           zx_get(gfm, 1));
  Value controls = element(
      "div", zx_props("style", "display:flex;flex-wrap:wrap;gap:8px"),
      zx_list(
          button("marked-mode", isInline ? "Inline" : "Block", zx_bind(toggle, mode)),
          button("marked-gfm", zx_truth(zx_get(gfm, 0)) ? "GFM on" : "GFM off",
                 zx_bind(toggle, gfm)),
          button("marked-reset", "Reset", zx_bind(reset, setters))));
  const char *label = "display:block;font:600 14px system-ui;margin:14px 0 6px";
  Value input = element(
      "textarea",
      zx_props("id", "marked-source", "value", zx_get(source, 0), "onInput",
               zx_get(source, 1), "style",
               "box-sizing:border-box;width:100%;height:108px;resize:vertical;"
               "border:1px solid #9eb6aa;border-radius:8px;padding:12px;color:#183a32;"
               "background:#f8fbfa;font:15px/1.5 monospace"),
      zx_array());
  Value output = element(
      "pre",
      zx_props("id", "marked-output", "style",
               "margin:0;min-height:70px;white-space:pre-wrap;"
               "overflow-wrap:anywhere;background:#12372e;color:#caf2db;padding:12px;"
               "border-radius:8px;font:14px/1.5 monospace"),
      html);
  return element(
      "section",
      zx_props("style", "padding:16px;margin:auto;max-width:720px;background:#fff;"
                        "color:#183a32;font:16px system-ui"),
      zx_list(controls,
              element("label", zx_props("htmlFor", "marked-source", "style", label),
                      "Markdown"),
              input, element("div", zx_props("style", label), "HTML"), output));
}

Value zx_view(void) {
  return element("window", zx_props("title", "Marked", "w", 600, "h", 420),
                 zx_call(REACT(createRoot), editor));
}
