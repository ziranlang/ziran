# Covers: stdlib.xml.etree.ElementTree.dump stdlib.xml.etree.ElementTree.tostringlist
import contextlib
import io
from xml.etree import ElementTree as ET

root = ET.fromstring('<doc a="&amp;">café 🐍<br/>tail</doc>')
for encoding in ('unicode', 'us-ascii', 'utf-8'):
    for method in ('xml', 'text'):
        parts = ET.tostringlist(root, encoding, method, xml_declaration=True,
                                short_empty_elements=False)
        print(parts)
        joined = ('' if encoding == 'unicode' else b'').join(parts)
        print(joined == ET.tostring(root, encoding, method, xml_declaration=True,
                                    short_empty_elements=False))
stream = io.StringIO()
with contextlib.redirect_stdout(stream):
    first = ET.dump(root)
    root.tail = 'end\n'
    second = ET.dump(elem=ET.ElementTree(root))
print(first, second, repr(stream.getvalue()))
node = ET.Element('a')
for size in (0, 4095, 4096, 8191, 8192, 16384):
    node.text = 'é' * size
    for codec in ('utf-8', 'us-ascii'):
        chunks = ET.tostringlist(node, encoding=codec)
        print(size, codec, list(map(len, chunks)), b''.join(chunks) == ET.tostring(node, codec))
