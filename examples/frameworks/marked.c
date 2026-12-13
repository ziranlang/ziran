#include <ziran_value.h>
#define REACT(name) zxv_import("../../modules/react", #name)
#define MARKED(name) zxv_import("../../modules/text/marked", #name)
#define element(tag, props, children)                                                  \
  zxv_call3(REACT(createElement), zxv_string(tag), props, children)
#define sample zxv_string("# Field notes\n\n**Route** · ~~North~~ South")

static zx_value at(zx_value state, int index) {
  return zxv_get(state, zxv_number(index));
}

static zx_value toggle(zx_value state, zx_value args) {
  return zxv_call1(at(state, 1), zxv_boolean(!zxv_truth(at(state, 0))));
}

static zx_value reset(zx_value states, zx_value args) {
  zxv_call1(at(at(states, 0), 1), sample);
  zxv_call1(at(at(states, 1), 1), zxv_boolean(0));
  zxv_call1(at(at(states, 2), 1), zxv_boolean(1));
  return zxv_undefined();
}

static zx_value button(const char *id, const char *name, zx_value click) {
  zx_value style = zxv_string("background:#e0ece6;color:#18533f;border:0;border-radius:"
                              "7px;padding:10px 14px;font:600 14px system-ui");
  return element("button",
                 zxv_record("id", zxv_string(id), "style", style, "onClick", click),
                 zxv_string(name));
}

static zx_value editor(zx_value context, zx_value args) {
  zx_value source = zxv_call1(REACT(useState), sample),
           mode = zxv_call1(REACT(useState), zxv_boolean(0)),
           gfm = zxv_call1(REACT(useState), zxv_boolean(1));
  int isInline = zxv_truth(at(mode, 0));
  zx_value parse = isInline ? MARKED(parseInline) : MARKED(parse);
  zx_value html = zxv_call2(parse, at(source, 0), zxv_record("gfm", at(gfm, 0)));
  zx_value controls = element(
      "div", zxv_record("style", zxv_string("display:flex;flex-wrap:wrap;gap:8px")),
      zxv_list(
          button("marked-mode", isInline ? "Inline" : "Block", zxv_bind(toggle, mode)),
          button("marked-gfm", zxv_truth(at(gfm, 0)) ? "GFM on" : "GFM off",
                 zxv_bind(toggle, gfm)),
          button("marked-reset", "Reset",
                 zxv_bind(reset, zxv_list(source, mode, gfm)))));
  zx_value label =
      zxv_string("display:block;font:600 14px system-ui;margin:14px 0 6px");
  zx_value input = element(
      "textarea",
      zxv_record("id", zxv_string("marked-source"), "value", at(source, 0), "onInput",
                 at(source, 1), "style",
                 zxv_string("box-sizing:border-box;width:100%;height:108px;resize:"
                            "vertical;border:1px solid "
                            "#9eb6aa;border-radius:8px;padding:12px;color:#183a32;"
                            "background:#f8fbfa;font:15px/1.5 monospace")),
      zxv_array());
  zx_value output = element(
      "pre",
      zxv_record("id", zxv_string("marked-output"), "style",
                 zxv_string("margin:0;min-height:70px;white-space:pre-wrap;overflow-"
                            "wrap:anywhere;background:#12372e;color:#caf2db;padding:"
                            "12px;border-radius:8px;font:14px/1.5 monospace")),
      html);
  return element(
      "section",
      zxv_record("style",
                 zxv_string("padding:16px;margin:auto;max-width:720px;background:#fff;"
                            "color:#183a32;font:16px system-ui")),
      zxv_list(
          controls,
          element("label",
                  zxv_record("htmlFor", zxv_string("marked-source"), "style", label),
                  zxv_string("Markdown")),
          input, element("div", zxv_record("style", label), zxv_string("HTML")),
          output));
}

zx_value zx_view(void) {
  return element("window",
                 zxv_record("title", zxv_string("Marked"), "w", zxv_number(600), "h",
                            zxv_number(420)),
                 zxv_call1(REACT(createRoot), zxv_bind(editor, zxv_undefined())));
}
