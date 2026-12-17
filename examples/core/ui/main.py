import binding as ui

rows = ui.gridRows([1, 2, 3, 4, 5], 2)
print(rows.length)
print(rows[2][0])
doc = ui.MarkdownView(ui.record("source", "# café 😀\n\n[Guide](./guide.md)"))
print(doc.children[0].tag)
print(doc.children[2].children[0].props.href)
