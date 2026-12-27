# Covers: stdlib.xml
# Reads: stdlib.xml.etree.ElementTree.Element.attrib stdlib.xml.etree.ElementTree.Element.tag stdlib.xml.etree.ElementTree.Element.tail stdlib.xml.etree.ElementTree.Element.text stdlib.xml.etree.ElementTree.XMLParser.entity stdlib.xml.etree.ElementTree.XMLParser.target
import xml.etree.ElementTree as ET

builder = ET.TreeBuilder()
parser = ET.XMLParser(target=builder)
print(parser.target is builder, parser.entity)
parser.feed('<root id="7">head<child class="a">content</child>tail</root>')
root = parser.close()
child = root[0]
print(root.tag, root.text, root.tail, root.attrib)
print(child.tag, child.text, child.tail, child.attrib)
attrs = child.attrib
attrs['label'] = 'new'
print(child.get('label'), child.attrib is attrs)
