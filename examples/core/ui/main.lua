local grid = require("ui.grid")
local markdown = require("ui.markdown")

local rows = grid.gridRows(table.array(1, 2, 3, 4, 5), 2)
print(#rows)
print(rows[3][1])
local doc = markdown.MarkdownView(table.torecord({
  source = "# café 😀\n\n[Guide](./guide.md)"
}))
print(doc.children[1].tag)
print(doc.children[3].children[1].props.href)
