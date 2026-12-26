# Covers: stdlib.xml
# Calls: stdlib.xml.etree.ElementTree.Element.iterfind stdlib.xml.etree.ElementTree.XML
from xml.etree.ElementTree import XML

r = XML('<r><a id="1"><a id="2"><x>value</x></a><b id="3"/></a><a id="4"/><b id="5"><x>last</x></b></r>')
for path in ['.//*','.//a','.//a/..','.//a/x/..','.//a[@id!="1"]', './/a[x]', './/a[x="value"]', './/x[.="last"]', './a[1]', './a[last()]', './a[last()-1]']:
    print(path, [(e.tag,e.get('id'),e.text) for e in r.iterfind(path)])
print([e.tag for e in r.iter('x')])
print(r.findtext('x', default='missing'))
