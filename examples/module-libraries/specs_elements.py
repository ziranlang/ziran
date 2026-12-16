"""Portable node construction; these assertions do not claim rendered interaction."""
from pathlib import Path

CASES = {
    'ui/dialog': [
        ('body = m.DialogBody({"children": "ZX dialog content"})', None),
        ('body.tag', 'div'),
        ('body.props.className', 'ziran-dialog-body'),
        ('body.children[0]', 'ZX dialog content'),
        ('actions = m.DialogActions({"children": ["Cancel", "Save"]})', None),
        ('actions.props.className', 'ziran-dialog-actions'),
        ('actions.children[0][0]', 'Cancel'),
        ('actions.children[0][1]', 'Save'),
    ],
    'react/svg': [
        ('line = m.Polyline({"points": [0, 0, 10, 20], "strokeWidth": 3, "strokeLinecap": "round", "strokeLinejoin": "bevel"})', None),
        ('line.tag', 'polyline'),
        ('line.props.points', '0 0 10 20'),
        ('line.props["stroke-width"]', 3),
        ('line.props["stroke-linecap"]', 'round'),
        ('line.props["stroke-linejoin"]', 'bevel'),
        ('svg = m.Svg({"width": 48, "height": 32, "children": [line]})', None),
        ('svg.tag', 'svg'),
        ('svg.props.width', 48),
        ('svg.children[0].props.points', '0 0 10 20'),
    ],
    'ui/markdown': [
        ('heading = m.MarkdownLineView({"line": {"kind": "heading", "level": 2, "marker": "##", "text": "ZX SDK", "spans": [{"text": "ZX", "style": "strong"}, {"text": " SDK", "style": "plain"}]}})', None),
        ('heading.tag', 'h2'),
        ('heading.children[0][0].tag', 'strong'),
        ('heading.children[0][0].children[0]', 'ZX'),
        ('heading.children[0][1]', ' SDK'),
        ('literal = m.MarkdownLineView({"line": {"kind": "heading", "level": 2, "marker": "##", "text": "**ZX**", "spans": []}, "literal": True})', None),
        ('literal.tag', 'p'),
        ('literal.children[0]', '**ZX**'),
        ('document = m.MarkdownView({"source": "# café 😀"})', None),
        ('document.props.className', 'ziran-markdown-document'),
        ('document.children[0].tag', 'h1'),
        ('document.children[0].children[0]', 'café 😀'),
        ('links = m.MarkdownView({"source": "[Guide][id]\\n\\n[id]: ./docs/guide.md \\\"Guide title\\\""})', None),
        ('links.children[0].children[0].tag', 'a'),
        ('links.children[0].children[0].props.href', './docs/guide.md'),
        ('links.children[0].children[0].props.title', 'Guide title'),
        ('html = m.MarkdownView({"source": "<p align=\\\"center\\\">A &amp; <strong>B</strong></p>"})', None),
        ('html.children[0].props.style', 'text-align:center;'),
        ('html.children[0].children[0]', 'A & '),
        ('html.children[0].children[1].tag', 'strong'),
        ('html.children[0].children[1].children[0]', 'B'),
        ('tasks = m.MarkdownView({"source": "- [x] done\\n- [ ] todo"})', None),
        ('tasks.children[0].tag', 'ul'),
        ('tasks.children[0].children[1].children[0].props.checked', True),
        ('tasks.children[0].children[1].children[0].props.disabled', True),
        ('parsed = m.MarkdownDocumentView({"document": {"children": [{"kind": "paragraph", "children": [{"kind": "strong", "children": [{"kind": "text", "text": "kept", "children": []}]}]}], "references": {}, "options": {}}})', None),
        ('parsed.children[0].tag', 'p'),
        ('parsed.children[0].children[0].tag', 'strong'),
        ('parsed.children[0].children[0].children[0]', 'kept'),
    ],
    'mui/material': [
        ('card = m.Card({"id": "example-card", "variant": "outlined", "square": True, "children": "ZX card"})', None),
        ('card.tag', 'div'),
        ('card.props.id', 'example-card'),
        ('card.props.className', 'mui-card mui-card-outlined mui-square'),
        ('card.children[0]', 'ZX card'),
        ('is_undefined(card.props.variant)', True),
        ('divider = m.Divider({"orientation": "vertical", "flexItem": True})', None),
        ('divider.tag', 'div'),
        ('divider.props.role', 'separator'),
        ('divider.props["aria-orientation"]', 'vertical'),
    ],
}

_root = Path(__file__).resolve().parents[2]
FIXTURES = {
    'ui/markdown': (
        'modules/ui/markdown-view.c', 'modules/ui/markdown.types.d.ts',
        'modules/ui/markdown.css', 'modules/ui/components.h', 'modules/ui/content.c',
        'modules/text/markdown_format.c', 'modules/text/html_format.c',
        'modules/text/value.h', 'modules/text/encoding.h', 'modules/text/uri.h',
    ) + tuple(str(path.relative_to(_root)) for path in
              sorted((_root / 'modules/text').glob('markdown*.h')))
      + tuple(str(path.relative_to(_root)) for path in
              sorted((_root / 'modules/text/html').glob('*')) if path.is_file())
}
