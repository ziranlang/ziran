# Covers: stdlib.plistlib stdlib.plistlib.InvalidFileException
import plistlib

for raw in [b'', b'not xml', b'bplist00', b'bplist00'+bytes(32)]:
    try:
        plistlib.loads(raw)
    except plistlib.InvalidFileException as e:
        print(type(e).__name__,str(e))
for value in [-1,2**64,'oops']:
    try:
        plistlib.UID(value)
    except (TypeError, ValueError) as e:
        print(type(e).__name__,str(e))
for value in [2**64, -2**63-1, {1:'v'},'a\x01b']:
    try:
        plistlib.dumps(value)
    except (TypeError,ValueError,OverflowError) as e:
        print(type(e).__name__,str(e))
