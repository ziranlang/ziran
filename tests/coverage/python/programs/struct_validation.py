# Covers: stdlib.struct stdlib.struct.error
import struct

# Text formats undergo ASCII encoding before the embedded-NUL check.
for fmt in ('i\0', b'\0x', '2x\0d', b'i\0d', b'i\xff', 'i\xff', 'i☺😀h', '\0😀', 'i\ud800'):
    for op in (struct.Struct, struct.calcsize, struct.pack, struct.unpack):
        try:
            if op is struct.pack:
                op(fmt, 1)
            elif op is struct.unpack:
                op(fmt, b'1234')
            else:
                op(fmt)
        except UnicodeEncodeError as error:
            print(error.encoding, error.object == fmt, error.start, error.end, error.reason, str(error))
        except struct.error as error:
            print(error.args)
