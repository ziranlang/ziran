# Covers: stdlib.xml
# Calls: stdlib.xml.etree.ElementTree.TreeBuilder stdlib.xml.etree.ElementTree.TreeBuilder.comment stdlib.xml.etree.ElementTree.TreeBuilder.pi stdlib.xml.etree.ElementTree.PI
import xml.etree.ElementTree as ET

for insert in (True, False):
    builder = ET.TreeBuilder(insert_comments=insert, insert_pis=insert)
    builder.start('entry', {})
    builder.data('before')
    comment = builder.comment('memo')
    builder.data('after')
    instruction = builder.pi('write', 'value')
    builder.end('entry')
    root = builder.close()
    print(comment.tag is ET.Comment, instruction.tag is ET.PI)
    print(ET.tostring(root, encoding='unicode'))
print(ET.tostring(ET.PI('target', 'parameters')))
