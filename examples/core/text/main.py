import binding as markdown

doc = markdown.parseDocument("# Notes\n\nHello **world**.")
print(doc.children[0].kind)
print(markdown.renderHtml(doc).strip())
