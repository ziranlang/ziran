# Covers: stdlib.xml stdlib._elementtree stdlib.io
# Calls: stdlib.xml.etree.ElementTree.XMLParser.close stdlib.xml.etree.ElementTree.XMLParser.feed stdlib.xml.etree.ElementTree.XMLPullParser stdlib.xml.etree.ElementTree.XMLPullParser.close stdlib.xml.etree.ElementTree.XMLPullParser.feed stdlib.xml.etree.ElementTree.XMLPullParser.read_events stdlib.xml.etree.ElementTree.fromstringlist stdlib.xml.etree.ElementTree.iterparse
import xml.etree.ElementTree as ET
from _elementtree import XMLParser, TreeBuilder
from io import BytesIO

p = ET.XMLPullParser(['start','end','comment','pi','start-ns','end-ns'])
for part in ['<a xmlns:x="u">he', 'llo<x:b k="1"', '/><!-- yes -->','<?abc def?><c>', 'text</c></a>']:
    p.feed(part)
    for kind, value in p.read_events():
        if kind.endswith('-ns'):
            print(kind, value)
        elif kind in ('pi','comment'):
            print(kind,value.text)
        else:
            print(kind,value.tag,value.text,value.tail)
print(p.close())
parts = [b'<a>', b'abc<!--a-->', b'<q/>z<?p i?>', b'</a>']
p = XMLParser(target=TreeBuilder(insert_comments=True, insert_pis=True))
for part in parts:
    p.feed(part)
print(ET.tostring(p.close()))
print(ET.tostring(ET.fromstringlist(parts)))
ctx = ET.iterparse(BytesIO(b''.join(parts)),events=['start','end'])
print([(ev,x.tag) for ev,x in ctx],ctx.root.tag)
