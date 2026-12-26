# Covers: stdlib.xml
# Calls: stdlib.xml.etree.ElementTree.Element.find stdlib.xml.etree.ElementTree.QName stdlib.xml.etree.ElementTree.fromstring stdlib.xml.etree.ElementTree.register_namespace
import xml.etree.ElementTree
from xml.etree.ElementTree import fromstring, tostring, register_namespace, QName, SubElement

ET = xml.etree.ElementTree
root = fromstring('<root xmlns="urn:a" xmlns:p="urn:b"><p:x p:k="abc"/><g><p:x/></g><p:x xmlns:p="urn:c"/></root>')
print([x.tag for x in root.iter()])
print(root[0].attrib, root.find('{urn:b}x').get('{urn:b}k'))
print([x.tag for x in root.findall('.//p:x', {'p':'urn:b'})])
print([x.tag for x in root.findall('g/p:x', {'':'urn:a','p':'urn:b'})])
print(tostring(root))
register_namespace('b','urn:b')
register_namespace('','urn:a')
print(tostring(root,encoding='unicode'))
print(str(QName('urn:b','leaf')))
ET.indent(root, space='  ')
print(tostring(root,encoding='unicode'))
