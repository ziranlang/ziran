"""Independent consumer assertions for the shared inert HTML fragment core."""
import json


def parse(source):
    return 'm.parseFragment(' + json.dumps(source, ensure_ascii=False) + ')'


CASES = {
    'text/html_format': [
        ('fragment = ' + parse('<div title="A&amp;B" data-code="✓"><p>Hello &copy; &#x1F331;<em>nested</em></p><ul><li>A<li>B</ul></div>'), None),
        ('fragment.children.length', 1),
        ('root = fragment.children[0]', None),
        ('root.kind', 'element'),
        ('root.tag', 'div'),
        ('root.attributes.title', 'A&B'),
        ('root.attributes["data-code"]', '✓'),
        ('root.children[0].tag', 'p'),
        ('root.children[0].children[0].kind', 'text'),
        ('root.children[0].children[0].text', 'Hello © 🌱'),
        ('root.children[0].children[1].tag', 'em'),
        ('root.children[0].children[1].children[0].text', 'nested'),
        ('root.children[1].tag', 'ul'),
        ('root.children[1].children.length', 2),
        ('root.children[1].children[1].children[0].text', 'B'),
        ('table = ' + parse('<table><tr><td>A<td>B</table>'), None),
        ('table.children[0].tag', 'table'),
        ('table.children[0].children[0].tag', 'tbody'),
        ('table.children[0].children[0].children[0].tag', 'tr'),
        ('table.children[0].children[0].children[0].children.length', 2),
        ('table.children[0].children[0].children[0].children[1].children[0].text', 'B'),
        ('raw = ' + parse('<details open><summary>More &trade;</summary><p>Résumé 日本語</p></details><script>if (a < b) value = "&amp;";</script>'), None),
        ('raw.children[0].tag', 'details'),
        ('raw.children[0].attributes.open', ''),
        ('raw.children[0].children[0].tag', 'summary'),
        ('raw.children[0].children[0].children[0].text', 'More ™'),
        ('raw.children[0].children[1].children[0].text', 'Résumé 日本語'),
        ('raw.children[1].tag', 'script'),
        ('raw.children[1].children[0].text', 'if (a < b) value = "&amp;";'),
        ('links = ' + parse('<a href="./guide?x=1&amp;y=2" title="Local guide">Guide</a><img src="images/logo.svg" alt="A &amp; B">'), None),
        ('links.children[0].attributes.href', './guide?x=1&y=2'),
        ('links.children[0].attributes.title', 'Local guide'),
        ('links.children[1].attributes.src', 'images/logo.svg'),
        ('links.children[1].attributes.alt', 'A & B'),
        ('mixed = ' + parse('before<!--ignored--><b>bold</b>after'), None),
        ('mixed.children.length', 3),
        ('mixed.children[0].text', 'before'),
        ('mixed.children[1].tag', 'b'),
        ('mixed.children[2].text', 'after'),
        ('nul = ' + parse('<p title="A&#0;B">before&#0;after &#0; &#x1F331; &#128;</p><p>tail</p>'), None),
        ('nul.children.length', 2),
        ('nul.children[0].attributes.title', 'A�B'),
        ('nul.children[0].children[0].text', 'before�after � 🌱 €'),
        ('nul.children[1].children[0].text', 'tail'),
        (parse('') + '.children.length', 0),
    ]
}
