# Covers: stdlib.xml.etree.ElementTree.tostring stdlib.xml.etree.ElementTree.tostringlist stdlib.codecs.ascii_encode stdlib.codecs.utf_8_encode
import codecs
from xml.etree import ElementTree as ET


for text in ('ascii', 'é\u0301🐍\U0010ffff', 'a\ud800b\udfffc', '\ud800\udfff'):
    print(codecs.ascii_encode(text, 'xmlcharrefreplace'))
    print(codecs.utf_8_encode(text, 'xmlcharrefreplace'))
    root = ET.Element('tag', value=text)
    root.text = text
    for encoding in ('us-ascii', 'utf-8'):
        result = ET.tostring(root, encoding)
        print(result, b''.join(ET.tostringlist(root, encoding)) == result)
