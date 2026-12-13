--!view
local xterm = require("../../modules/terminal/xterm")
local terminal = xterm.Terminal(table.torecord({
  allowProposedApi = true,
  cols = 34, rows = 9, scrollback = 80, fontSize = 14,
  theme = table.torecord({ foreground = "#dfebe8", background = "#101e25", cursor = "#78e8bb" })
}))
terminal.unicode.register(xterm.unicode15)
terminal.unicode.activeVersion = xterm.unicode15.version

local prompt = "\x1b[1;38;2;120;232;187mzx > \x1b[0m"

local function reset()
  terminal.reset()
  terminal.writeln("\x1b[1mTerminal lab\x1b[0m")
  terminal.writeln("Type here. Enter starts a line.")
  terminal.write(prompt)
end

local function colors()
  terminal.writeln("\r\n\x1b[91mRed  \x1b[92mGreen  \x1b[94mBlue  \x1b[93mGold\x1b[0m")
  terminal.write(prompt)
end

local function history()
  terminal.writeln("")
  for i = 1, 18 do
    terminal.writeln("History line " .. i)
  end
  terminal.write(prompt)
end

terminal.onData(function(key)
  if key == "\r" then
    terminal.write("\r\n" .. prompt)
  elseif key == "\x7f" or key == "\b" then
    if terminal.buffer.active.cursorX > 5 then
      terminal.write("\b \b")
    end
  elseif string.byte(key) >= 32 then
    terminal.write(key)
  end
end)

local function element(tag, props, ...)
  return table.torecord({ tag = tag, props = table.torecord(props), children = table.array(...) })
end

local function button(id, label, click)
  return element("button", {
    id = id, onClick = click,
    style = "background:#25404b;color:#e3f5ef;border:0;border-radius:7px;padding:9px 14px;font:600 14px system-ui"
  }, label)
end

reset()
return element("window", { title = "Terminal lab", w = 520, h = 278 },
  element("section", { style = "background:#101e25;padding:16px;box-sizing:border-box;min-height:100%" },
    element("div", { style = "display:flex;gap:8px;margin-bottom:16px" },
      button("xterm-colors", "Colors", colors),
      button("xterm-history", "History", history),
      button("xterm-reset", "Reset", reset)),
    terminal.open()))
