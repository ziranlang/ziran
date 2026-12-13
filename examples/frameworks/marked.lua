--!view
local react = require("../../modules/react")
local marked = require("../../modules/text/marked")
local sample = "# Field notes\n\n**Route** · ~~North~~ South"
local button = "background:#e0ece6;color:#18533f;border:0;border-radius:7px;padding:10px 14px;font:600 14px system-ui"
local label = "display:block;font:600 14px system-ui;margin:14px 0 6px"

local function element(tag, props, ...)
  return react.createElement(tag, table.torecord(props), table.array(...))
end

local function editor()
  local source = react.useState(sample)
  local inline = react.useState(false)
  local gfm = react.useState(true)
  local document = react.useState(marked.createDocument)[1]
  local parse = inline[1] and document.parseInline or document.parse
  local html = parse(source[1], table.torecord({ gfm = gfm[1] }))

  local function reset()
    source[2](sample)
    inline[2](false)
    gfm[2](true)
  end

  return element("section", {
    style = "padding:16px;margin:auto;max-width:720px;background:#fff;color:#183a32;font:16px system-ui"
  },
    element("div", { style = "display:flex;flex-wrap:wrap;gap:8px" },
      element("button", {
        id = "marked-mode", style = button,
        onClick = function() inline[2](not inline[1]) end
      }, inline[1] and "Inline" or "Block"),
      element("button", {
        id = "marked-gfm", style = button,
        onClick = function() gfm[2](not gfm[1]) end
      }, gfm[1] and "GFM on" or "GFM off"),
      element("button", { id = "marked-reset", style = button, onClick = reset }, "Reset")
    ),
    element("label", { htmlFor = "marked-source", style = label }, "Markdown"),
    element("textarea", {
      id = "marked-source", value = source[1],
      style = "box-sizing:border-box;width:100%;height:108px;resize:vertical;border:1px solid #9eb6aa;border-radius:8px;padding:12px;color:#183a32;background:#f8fbfa;font:15px/1.5 monospace",
      onInput = function(value) source[2](value) end
    }),
    element("div", { style = label }, "HTML"),
    element("pre", {
      id = "marked-output",
      style = "margin:0;min-height:70px;white-space:pre-wrap;overflow-wrap:anywhere;background:#12372e;color:#caf2db;padding:12px;border-radius:8px;font:14px/1.5 monospace"
    }, html)
  )
end

return element("window", { title = "Marked", w = 600, h = 420 }, react.createRoot(editor))
