# Covers: stdlib.xml stdlib._elementtree stdlib.pathlib
import xml.etree.ElementTree as ET
from _elementtree import TreeBuilder
from pathlib import Path

b = TreeBuilder()
b.start('root',{'k':'v'})
b.data('a')
b.data('b')
b.start('c',{})
b.end('c')
b.data('tail')
b.end('root')
root=b.close()
print(root.text,root[0].tail)
root.append(ET.Comment(' yo '))
root.append(ET.ProcessingInstruction('test','now'))
print(ET.tostring(root))
ET.ElementTree(root).write('out.xml',encoding='utf-8',xml_declaration=True)
print(Path('out.xml').read_bytes())
print(ET.tostring(ET.parse('out.xml').getroot()))
