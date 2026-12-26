# Covers: stdlib.plistlib stdlib.io
# Calls: stdlib.plistlib.UID stdlib.plistlib.dump
from plistlib import dump, loads, UID, FMT_BINARY
from io import BytesIO

for obj in [[None, True, False, 0, 255,256,65535,65536,2**32,-1,1.25],{'z':b'\x00\xff','a':'é🍏','a2':'é🍏','nul':'a\0b'},[UID(0),UID(258),UID(65536)],list(range(20)),{},['',[],{}]]:
    f = BytesIO()
    dump(obj,f, fmt=FMT_BINARY)
    raw=f.getvalue()
    print(list(raw))
    print(loads(raw))
