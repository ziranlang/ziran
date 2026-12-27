# Covers: stdlib.xml stdlib.xml.etree.ElementTree.VERSION
# Calls: stdlib.xml.etree.ElementTree.ElementTree.parse stdlib.xml.etree.ElementTree.ElementTree.findtext stdlib.xml.etree.ElementTree.ElementTree.findall stdlib.xml.etree.ElementTree.ElementTree.iterfind stdlib.xml.etree.ElementTree.indent
from io import BytesIO
import xml.etree.ElementTree as ET

print(ET.VERSION)
source = BytesIO(b'<root><g><a id="1">first</a><a id="2">second</a></g><g><a id="3"/></g></root>')
tree = ET.ElementTree()
root = tree.parse(source)
print(root is tree.getroot(), source.closed)
print(tree.findtext('g/a'), tree.findtext('g/missing', 'empty'))
print([a.get('id') for a in tree.findall('.//a')])
print([a.text for a in tree.iterfind('g/a')])
print(ET.indent(tree, space=' '))
print(ET.tostring(root, encoding='unicode'))
