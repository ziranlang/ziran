# Covers: stdlib.xml stdlib.io
# Calls: stdlib.xml.etree.ElementTree.Element.findall stdlib.xml.etree.ElementTree.Element.findtext stdlib.xml.etree.ElementTree.ElementTree.find stdlib.xml.etree.ElementTree.ElementTree.getroot stdlib.xml.etree.ElementTree.ElementTree.iter stdlib.xml.etree.ElementTree.ElementTree.write stdlib.xml.etree.ElementTree.XMLID
from xml.etree import ElementTree as ET
from io import BytesIO, StringIO

src = '''<?xml version="1.0"?>
<root>Hello<!-- skip --> there<?abc x?><a id="42">A&amp;B&#33; &#x24;</a>tail<a id="x"/>text
<g><a lang="es"><![CDATA[<Hola> &]]></a></g></root>'''
root, ids = ET.XMLID(src)
print(ids['42'].text, ids['x'].tail, root.text)
for path in ['a','./g/a','.//a','*',"a[@id='x']",'a[1]','a[last()]','.//a[@lang]']:
    print(path, [(e.tag,e.get('id'),e.text) for e in root.findall(path)])
print(root.findtext('a'),root.findtext('a[2]','no'),root.findtext('x','no'))
print(list(root.itertext()),ET.tostring(root,encoding='unicode'))
for source in [BytesIO(src.encode()),StringIO(src)]:
    tree = ET.parse(source)
    print(source.closed, tree.getroot().tag, [e.tag for e in tree.iter()],tree.find('g/a').text)
    data = BytesIO()
    tree.write(data, encoding='utf-8')
    print(data.getvalue())
