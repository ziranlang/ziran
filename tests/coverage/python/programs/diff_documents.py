# Covers: stdlib.difflib.HtmlDiff stdlib.difflib.Differ
# Calls: stdlib.difflib.Differ.compare stdlib.difflib.HtmlDiff.make_file stdlib.difflib.HtmlDiff.make_table
import difflib

old = ['one\n', 'a < b\n', 'last\n']
new = ['one\n', 'a & b\n', 'last\n', 'extra\n']
renderer = difflib.HtmlDiff()
table = renderer.make_table(old, new, 'old', 'new', context=True, numlines=1)
page = renderer.make_file(old, new, 'old', 'new')
for html in (table, page):
    print(len(html), html.count('<tr>'), 'a&nbsp;&lt;&nbsp;b' in html, '&amp;' in html)
    print(html.splitlines()[1:3], html.splitlines()[-3:])
differ = difflib.Differ()
print(list(differ.compare(old, new)))
