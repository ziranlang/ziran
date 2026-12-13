#include <ziran_value.h>

#define get(object, name) zxv_get(object, zxv_string(name))
#define prompt "\033[1;38;2;120;232;187mzx > \033[0m"

static zx_value action(zx_value context, zx_value args) {
  zx_value terminal = get(context, "terminal");
  zx_value write = get(terminal, "write"), writeln = get(terminal, "writeln");
  int op = (int)zxv_as_number(get(context, "op"));
  if (op == 0) {
    zxv_call0(get(terminal, "reset"));
    zxv_call1(writeln, zxv_string("\033[1mTerminal lab\033[0m"));
    zxv_call1(writeln, zxv_string("Type here. Enter starts a line."));
  } else if (op == 1) {
    zxv_call1(writeln,
              zxv_string(
                  "\r\n\033[91mRed  \033[92mGreen  \033[94mBlue  \033[93mGold\033[0m"));
  } else {
    zxv_call1(writeln, zxv_string(""));
    for (int i = 1; i <= 18; i++) {
      zxv_call1(writeln,
                zxv_concat(zxv_string("History line "), zxv_to_string(zxv_number(i))));
    }
  }
  zxv_call1(write, zxv_string(prompt));
  return zxv_undefined();
}

static zx_value input(zx_value terminal, zx_value args) {
  zx_value key = zxv_get(args, zxv_number(0)), write = get(terminal, "write");
  int code = (int)zxv_char_code(key, 0);
  if (code == 13) {
    zxv_call1(write, zxv_string("\r\n" prompt));
  } else if (code == 127 || code == 8) {
    zx_value active = get(get(terminal, "buffer"), "active");
    if (zxv_as_number(get(active, "cursorX")) > 5) {
      zxv_call1(write, zxv_string("\b \b"));
    }
  } else if (code >= 32) {
    zxv_call1(write, key);
  }
  return zxv_undefined();
}

static zx_value element(const char *name, zx_value props, zx_value children) {
  return zxv_record("tag", zxv_string(name), "props", props, "children", children);
}

static zx_value button(zx_value t, int op, const char *id, const char *label) {
  zx_value style = zxv_string("background:#25404b;color:#e3f5ef;border:0;border-radius:"
                              "7px;padding:9px 14px;font:600 14px system-ui");
  zx_value ctx = zxv_record("terminal", t, "op", zxv_number(op));
  return element("button",
                 zxv_record("id", zxv_string(id), "style", style, "onClick",
                            zxv_bind(action, ctx)),
                 zxv_list(zxv_string(label)));
}

zx_value zx_view(void) {
  zx_value create = zxv_import("../../modules/terminal/xterm", "Terminal");
  zx_value theme = zxv_record("foreground", zxv_string("#dfebe8"), "background",
                              zxv_string("#101e25"), "cursor", zxv_string("#78e8bb"));
  zx_value t = zxv_call1(
      create, zxv_record("cols", zxv_number(34), "rows", zxv_number(9), "scrollback",
                         zxv_number(80), "fontSize", zxv_number(14), "theme", theme));
  zxv_call1(get(t, "onData"), zxv_bind(input, t));
  action(zxv_record("terminal", t, "op", zxv_number(0)), zxv_array());
  zx_value bar = element(
      "div", zxv_record("style", zxv_string("display:flex;gap:8px;margin-bottom:16px")),
      zxv_list(button(t, 1, "xterm-colors", "Colors"),
               button(t, 2, "xterm-history", "History"),
               button(t, 0, "xterm-reset", "Reset")));
  zx_value section = element(
      "section",
      zxv_record(
          "style",
          zxv_string(
              "background:#101e25;padding:16px;box-sizing:border-box;min-height:100%")),
      zxv_list(bar, zxv_call0(get(t, "open"))));
  return element("window",
                 zxv_record("title", zxv_string("Terminal lab"), "w", zxv_number(520),
                            "h", zxv_number(278)),
                 zxv_list(section));
}
