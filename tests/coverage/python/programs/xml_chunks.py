# Covers: stdlib.xml stdlib.pyexpat
# Calls: stdlib.xml.etree.ElementTree.XMLParser
from xml.etree import ElementTree as ET
import pyexpat

raw = '<r xmlns="u" a="a\tb&#9;b">π&#x1F34F;\r\nx&amp;y<![CDATA[<]]><!-- test --></r>'.encode()
for width in [1,2,3,5,7,15,100]:
    p = ET.XMLParser()
    for i in range(0,len(raw),width):
        p.feed(raw[i:i+width])
    root = p.close()
    print(root.tag, root.attrib, repr(root.text))
p = pyexpat.ParserCreate()
p.ordered_attributes = True
p.StartElementHandler = lambda tag, attrs: print(tag, attrs)
p.Parse('<x a="value" k="&lt;abc&gt;"/>', True)
