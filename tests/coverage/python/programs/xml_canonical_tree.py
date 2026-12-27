# Covers: stdlib.xml
# Calls: stdlib.xml.etree.ElementTree.ElementTree.write_c14n
import xml.etree.ElementTree as ET
from io import BytesIO

out = BytesIO()
tree = ET.ElementTree(ET.fromstring("<root a='1'/>"))
try:
    print(tree.write_c14n(out))
except ValueError as error:
    print(type(error).__name__, str(error), out.getvalue())


def output(target, **kwargs):
    print(target is out, kwargs)
    target.write(b'marker')
    return 42


tree.write = output
print(tree.write_c14n(out), out.getvalue())
