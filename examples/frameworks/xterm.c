#include <zx.h>

#define prompt "\033[1;38;2;120;232;187mzx > \033[0m"

static void reset(Value terminal) {
  Value writeln = zx_get(terminal, "writeln");
  zx_call(zx_get(terminal, "reset"));
  zx_call(writeln, "\033[1mTerminal lab\033[0m");
  zx_call(writeln, "Type here. Enter starts a line.");
  zx_call(zx_get(terminal, "write"), prompt);
}

static void colors(Value terminal) {
  zx_call(zx_get(terminal, "writeln"),
          "\r\n\033[91mRed  \033[92mGreen  \033[94mBlue  \033[93mGold\033[0m");
  zx_call(zx_get(terminal, "write"), prompt);
}

static void history(Value terminal) {
  Value writeln = zx_get(terminal, "writeln");
  zx_call(writeln, "");
  for (int i = 1; i <= 18; i++) {
    zx_call(writeln, zx_join("History line ", i));
  }
  zx_call(zx_get(terminal, "write"), prompt);
}

static void input(Value terminal, Value key) {
  Value write = zx_get(terminal, "write");
  int code = (int)zx_char_code(key, 0);
  if (code == 13) {
    zx_call(write, "\r\n" prompt);
  } else if (code == 127 || code == 8) {
    Value active = zx_get(zx_get(terminal, "buffer"), "active");
    if (zx_number(zx_get(active, "cursorX")) > 5) {
      zx_call(write, "\b \b");
    }
  } else if (code >= 32) {
    zx_call(write, key);
  }
}

static Value element(const char *name, Value props, Value children) {
  return zx_props("tag", name, "props", props, "children", children);
}

static Value button(const char *id, const char *label, Value click) {
  const char *style = "background:#25404b;color:#e3f5ef;border:0;border-radius:"
                      "7px;padding:9px 14px;font:600 14px system-ui";
  return element("button", zx_props("id", id, "style", style, "onClick", click),
                 zx_list(label));
}

Value zx_view(void) {
  Value create = zx_import("../../modules/terminal/xterm", "Terminal");
  Value theme =
      zx_props("foreground", "#dfebe8", "background", "#101e25", "cursor", "#78e8bb");
  Value terminal =
      zx_call(create, zx_props("allowProposedApi", zx_bool(1), "cols", 34, "rows", 9,
                               "scrollback", 80, "fontSize", 14, "theme", theme));
  Value unicode = zx_get(terminal, "unicode");
  Value provider = zx_import("../../modules/terminal/xterm", "unicode15");
  zx_method(unicode, "register", provider);
  zx_set(unicode, "activeVersion", zx_get(provider, "version"));
  zx_call(zx_get(terminal, "onData"), zx_bind(input, terminal));
  reset(terminal);
  Value bar =
      element("div", zx_props("style", "display:flex;gap:8px;margin-bottom:16px"),
              zx_list(button("xterm-colors", "Colors", zx_bind(colors, terminal)),
                      button("xterm-history", "History", zx_bind(history, terminal)),
                      button("xterm-reset", "Reset", zx_bind(reset, terminal))));
  Value section = element(
      "section",
      zx_props("style",
               "background:#101e25;padding:16px;box-sizing:border-box;min-height:100%"),
      zx_list(bar, zx_call(zx_get(terminal, "open"))));
  return element("window", zx_props("title", "Terminal lab", "w", 520, "h", 278),
                 zx_list(section));
}
