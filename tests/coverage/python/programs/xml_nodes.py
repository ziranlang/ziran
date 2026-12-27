# Covers: stdlib.xml stdlib._elementtree stdlib.xml.etree.ElementTree.Element
# Calls: stdlib.xml.etree.ElementTree.Element.append stdlib.xml.etree.ElementTree.Element.clear stdlib.xml.etree.ElementTree.Element.extend stdlib.xml.etree.ElementTree.Element.get stdlib.xml.etree.ElementTree.Element.insert stdlib.xml.etree.ElementTree.Element.items stdlib.xml.etree.ElementTree.Element.iter stdlib.xml.etree.ElementTree.Element.itertext stdlib.xml.etree.ElementTree.Element.keys stdlib.xml.etree.ElementTree.Element.makeelement stdlib.xml.etree.ElementTree.Element.remove stdlib.xml.etree.ElementTree.Element.set stdlib.xml.etree.ElementTree.SubElement stdlib.xml.etree.ElementTree.iselement stdlib.xml.etree.ElementTree.tostring
import xml.etree.ElementTree as ET
from _elementtree import Element

root = Element('doc', {'id':'1'}, lang='es')
root.text = 'head'
a = ET.SubElement(root, 'item', key='a')
a.text, a.tail = 'one & two', 'after'
b = ET.SubElement(root, 'item', {'key':'b'})
b.set('more', '<"\n>')
c = b.makeelement('child', {})
b.append(c)
c.text = 'á🍏'
print(ET.Element is Element, ET.iselement(root), ET.iselement(5), root.tag, root.attrib, root.keys(), root.items())
print(len(root), [x.get('key','?') for x in root], root[-1] is b, root[0] is a)
print([x.tag for x in root.iter()], list(root.itertext()))
print(ET.tostring(root), ET.tostring(root,encoding='unicode'))
print(ET.tostring(root,encoding='utf-8',xml_declaration=True,short_empty_elements=False))
print(ET.tostring(root,method='text',encoding='unicode'))
root.remove(a)
root.insert(0, Element('before'))
root.extend([a, Element('after')])
print([x.tag for x in root[1:]], [x.tag for x in root[::-1]])
root.clear()
print(root.tag, len(root), root.attrib, root.text, root.tail, ET.tostring(root))
