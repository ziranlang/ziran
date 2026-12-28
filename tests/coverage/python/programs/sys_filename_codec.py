# Covers: stdlib.sys.getfilesystemencodeerrors stdlib.os.fsdecode stdlib.os.fsencode
import sys
import os

codec = sys.getfilesystemencoding()
errors = sys.getfilesystemencodeerrors()
print(codec, errors)
for raw in (b'plain', b'caf\xc3\xa9', b'x\x80\xff', b'\xc3', b'\xe2\x82', b'\xf0\x9f\x90\x8d'):
    decoded = os.fsdecode(raw)
    print(ascii(decoded), os.fsencode(decoded) == raw)
    print(raw.decode(codec, errors) == decoded, decoded.encode(codec, errors) == raw)
for args in ((0,), ('utf-8', 'strict')):
    try:
        sys.getfilesystemencodeerrors(*args)
    except TypeError as exc:
        print(str(exc))
try:
    sys.getfilesystemencodeerrors(errors='strict')
except TypeError as exc:
    print(str(exc))
