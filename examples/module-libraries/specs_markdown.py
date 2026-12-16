"""Neutral Markdown document API, shared with Marked and the editor."""
CASES = {
    'text/markdown_format': [
        ('doc = m.parseDocument("# café 😀")', None),
        ('doc.children[0].kind', 'heading'),
        ('doc.children[0].attributes.depth', 1),
        ('doc.children[0].children[0].text', 'café 😀'),
        ('m.renderHtml(doc)', '<h1>café 😀</h1>\n'),
        ('m.parseInline("**ZX**")[0].kind', 'strong'),
        ('m.renderHtml(m.parseDocument(""))', ''),
        ('grid = m.parseDocument("| a |\\n| --- |\\n| b |", {"gfm": True})', None),
        ('grid.children[0].kind', 'table'),
        ('grid.children[0].children[0].children[0].attributes.header', True),
        ('reference = m.parseDocument("[x][id]\\n\\n[id]: /ok")', None),
        ('m.renderHtml(reference)', '<p><a href="/ok">x</a></p>\n'),
    ],
}
