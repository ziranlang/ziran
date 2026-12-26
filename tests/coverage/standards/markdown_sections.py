"""Authored Markdown → HTML comparisons, independent of the numbered examples.

Introductory headings sample the conventions they discuss. Appendix probes
check observable consequences only. No output can prove an internal strategy,
historical claim, or complete coverage of the prose under a heading.
"""
import json
from pathlib import Path


SHARED = {
    'introduction': ('# Journal\n\nA *note*.', '<h1>Journal</h1>\n<p>A <em>note</em>.</p>\n'),
    'what-is-markdown-': ('Plain **writing**.', '<p>Plain <strong>writing</strong>.</p>\n'),
    'why-is-a-spec-needed-': ('field_name_here', '<p>field_name_here</p>\n'),
    'about-this-document': ('trail   \nnext', '<p>trail<br />\nnext</p>\n'),
    'preliminaries': ('café\r\n \t\r\n茶', '<p>café</p>\n<p>茶</p>\n'),
    'characters-and-lines': ('one\rtwo\r\nthree\nfour', '<p>one\ntwo\nthree\nfour</p>\n'),
    'tabs': ('  \talpha\tbeta', '<pre><code>alpha\tbeta\n</code></pre>\n'),
    'insecure-characters': ('left\x00right', '<p>left�right</p>\n'),
    'backslash-escapes': (r'\*literal\* \q', '<p>*literal* \\q</p>\n'),
    'entity-and-numeric-character-references': ('&copy; &#65; &#x3C;', '<p>© A &lt;</p>\n'),
    'blocks-and-inlines': ('## *First*\n**Second**', '<h2><em>First</em></h2>\n<p><strong>Second</strong></p>\n'),
    'precedence': ('*open\n# close*', '<p>*open</p>\n<h1>close*</h1>\n'),
    'container-blocks-and-leaf-blocks': ('> # Inside', '<blockquote>\n<h1>Inside</h1>\n</blockquote>\n'),
    'leaf-blocks': ('# Top\n***\nEnd', '<h1>Top</h1>\n<hr />\n<p>End</p>\n'),
    'thematic-breaks': ('  *  *  *  *', '<hr />\n'),
    'atx-headings': ('  ### Sand # dune ###  ', '<h3>Sand # dune</h3>\n'),
    'setext-headings': ('North\n*East*\n===', '<h1>North\n<em>East</em></h1>\n'),
    'indented-code-blocks': ('    *raw* & <x>', '<pre><code>*raw* &amp; &lt;x&gt;\n</code></pre>\n'),
    'fenced-code-blocks': ('~~~js extra\na < b\n~~~~', '<pre><code class="language-js">a &lt; b\n</code></pre>\n'),
    'html-blocks': ('<div>\n*raw*\n</div>\n\n*live*', '<div>\n*raw*\n</div>\n<p><em>live</em></p>\n'),
    'link-reference-definitions': ('[Map]: /first\n[map]: /last\n\n[MAP]', '<p><a href="/first">MAP</a></p>\n'),
    'paragraphs': ('  red\n   blue  ', '<p>red\nblue</p>\n'),
    'blank-lines': ('lake\n \t \n\nshore', '<p>lake</p>\n<p>shore</p>\n'),
    'container-blocks': ('> - nest', '<blockquote>\n<ul>\n<li>nest</li>\n</ul>\n</blockquote>\n'),
    'block-quotes': ('> quoted\nlazy', '<blockquote>\n<p>quoted\nlazy</p>\n</blockquote>\n'),
    'list-items': ('12. door\n\n    step', '<ol start="12">\n<li>\n<p>door</p>\n<p>step</p>\n</li>\n</ol>\n'),
    'motivation': ('- parent\n  - child', '<ul>\n<li>parent\n<ul>\n<li>child</li>\n</ul>\n</li>\n</ul>\n'),
    'lists': ('- oak\n\n- elm', '<ul>\n<li>\n<p>oak</p>\n</li>\n<li>\n<p>elm</p>\n</li>\n</ul>\n'),
    'inlines': ('*tree* `leaf`', '<p><em>tree</em> <code>leaf</code></p>\n'),
    'code-spans': ('`` a`b\nc ``', '<p><code>a`b c</code></p>\n'),
    'emphasis-and-strong-emphasis': ('**dark *ink***', '<p><strong>dark <em>ink</em></strong></p>\n'),
    'links': ('[go](/a(b) "tip")', '<p><a href="/a(b)" title="tip">go</a></p>\n'),
    'images': ('![a *red* fox](/fox)', '<p><img src="/fox" alt="a red fox" /></p>\n'),
    'autolinks': ('<a@example.org>', '<p><a href="mailto:a@example.org">a@example.org</a></p>\n'),
    'raw-html': ('a <i>*b*</i> c', '<p>a <i><em>b</em></i> c</p>\n'),
    'hard-line-breaks': ('port\\\nstarboard', '<p>port<br />\nstarboard</p>\n'),
    'soft-line-breaks': ('day \n night', '<p>day\nnight</p>\n'),
    'textual-content': ('π < 4 & 5 > π', '<p>π &lt; 4 &amp; 5 &gt; π</p>\n'),
    'appendix-a-parsing-strategy': ('> [go][p]\n\n[p]: /path', '<blockquote>\n<p><a href="/path">go</a></p>\n</blockquote>\n'),
    'overview': ('[road]\n---\n\n[road]: /r', '<h2><a href="/r">road</a></h2>\n'),
    'phase-1-block-structure': ('> - first\n\n# outside', '<blockquote>\n<ul>\n<li>first</li>\n</ul>\n</blockquote>\n<h1>outside</h1>\n'),
    'phase-2-inline-structure': ('*[turn][dir]*\n\n[dir]: /left', '<p><em><a href="/left">turn</a></em></p>\n'),
    'an-algorithm-for-parsing-nested-emphasis-and-links': (
        '**[a *bird*](/b)**', '<p><strong><a href="/b">a <em>bird</em></a></strong></p>\n'),
    'look-for-link-or-image': ('[outer [inner](/i)](/o)', '<p>[outer <a href="/i">inner</a>](/o)</p>\n'),
    'process-emphasis': ('***both*** and *open', '<p><em><strong>both</strong></em> and *open</p>\n'),
}

GFM = {
    'what-is-github-flavored-markdown-': ('# ~~Old~~ *New*', '<h1><del>Old</del> <em>New</em></h1>\n'),
    'tables-extension-': ('| City |\n| --- |\n| *Lima* |',
                          '<table>\n<thead>\n<tr>\n<th>City</th>\n</tr>\n</thead>\n<tbody>\n<tr>\n'
                          '<td><em>Lima</em></td>\n</tr>\n</tbody>\n</table>\n'),
    'task-list-items-extension-': ('- [X] ship', '<ul>\n<li><input checked="" disabled="" type="checkbox"> ship</li>\n</ul>\n'),
    'strikethrough-extension-': ('~~*removed*~~', '<p><del><em>removed</em></del></p>\n'),
    'autolinks-extension-': ('See www.example.org.', '<p>See <a href="http://www.example.org">www.example.org</a>.</p>\n'),
    'disallowed-raw-html-extension-': ('a <title>x</title> b', '<p>a &lt;title>x&lt;/title> b</p>\n'),
}


def sections(name, examples):
    gfm = name == 'gfm'
    probes = {**SHARED, **(GFM if gfm else {})}
    inventory = Path(__file__).resolve().parents[1] / name / 'inventory.json'
    features = json.loads(inventory.read_text())['features']
    rows = []
    seen = {row['input'].rstrip('\n') for row in examples}
    for feature in features:
        if feature['category'] != 'Specification sections':
            continue
        text, expected = probes.pop(feature['name'])
        if text.rstrip('\n') in seen:
            raise ValueError(f'{name}: repeated probe {feature["id"]}')
        seen.add(text.rstrip('\n'))
        rows.append(dict(feature, input=text, expected=expected,
                         options=dict(gfm=gfm, autolinks=gfm, tagfilter=gfm)))
    if probes:
        raise ValueError(f'{name}: unmapped sections {sorted(probes)}')
    return rows
