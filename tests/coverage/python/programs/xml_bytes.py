# Covers: builtin.bytes stdlib.io stdlib.xml
from io import BytesIO
from xml.etree.ElementTree import iterparse

for sep in [bytes(), bytes([255, 58]), bytes(1)]:
    for parts in [[], [b''], [b'a', b'\xff', b''], [bytearray(b'b'), memoryview(b'c')]]:
        print(repr(sep.join(parts)), list(sep.join(iter(parts))))
try:
    b''.join([b'ok', 'bad'])
except TypeError as e:
    print(str(e))
source = BytesIO(b''.join((chunk for chunk in [b'<data>', b'<a/>', b'</data>'])))
for kind, element in iterparse(source):
    print(kind, element.tag)
