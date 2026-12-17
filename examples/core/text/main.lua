local markdown = require("text.markdown_format")

local doc = markdown.parseDocument("# Notes\n\nHello **world**.")
print(doc.children[1].kind)
local html = string.gsub(markdown.renderHtml(doc), "%s+$", "")
print(html)
