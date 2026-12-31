# Covers: stdlib.struct stdlib.struct.error
import struct

# Text formats undergo ASCII encoding before the embedded-NUL check.
for fmt in ('i\0', b'\0x', '2x\0d', b'i\0d', b'i\xff', 'i\xff', 'i☺😀h', '\0😀', 'i\ud800',
            '\u0169', '<\u0169', '\u013ci'):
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

# Native pointers accept the signed lower bound and the unsigned upper bound.
# Exercise scalar, bytes-format and aligned multi-field paths independently.
for fmt in ('P', b'@P', '@xP'):
    for value in (-2**63 - 1, -2**63, -1, 0, 2**64 - 1, 2**64):
        try:
            raw = struct.pack(fmt, value)
            print(fmt, raw.hex(), struct.unpack(fmt, raw))
        except struct.error as error:
            print(error.args)
