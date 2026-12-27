# Covers: stdlib.os.fsdecode stdlib.os.fsencode stdlib.os.getcwd stdlib.os.getcwdb
import os
from pathlib import PurePath

for filename in ('file', 'é文字𝄞', b'\x80bad\xc0\xaf', b'\xed\xa0\x80', b'\xf0\x9f', b'\x00', PurePath('test', 'é')):
    raw = os.fsencode(filename)
    text = os.fsdecode(filename)
    print(raw, [ord(char) for char in text], os.fsencode(text) == raw)
print(os.fsdecode(os.getcwdb()) == os.getcwd(), os.path.isabs(os.getcwd()))
for value in (33, None):
    try:
        os.fsencode(value)
    except TypeError as error:
        print(str(error))
