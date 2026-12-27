# Covers: stdlib.binascii.b2a_uu stdlib.binascii.a2b_uu stdlib.binascii.crc_hqx
import binascii

for raw in (b'', b'\x00', b'\x00\xff', b'XYZ', b'hello world', bytes(range(45))):
    for tick in (False, True):
        encoded = binascii.b2a_uu(memoryview(raw), backtick=tick)
        print(encoded, binascii.a2b_uu(encoded) == raw, binascii.a2b_uu(encoded.decode('ascii')) == raw)
    print([binascii.crc_hqx(bytearray(raw), initial) for initial in (0, 1, 65535, -1)])
for line in (b'!', b'!A', b'!A\r\n', b'!\t', b'!AAA', b'  !'):
    try:
        print(binascii.a2b_uu(line))
    except binascii.Error as error:
        print(type(error).__name__, str(error))
try:
    binascii.b2a_uu(b'x' * 46)
except binascii.Error as error:
    print(str(error))
print(binascii.crc_hqx(b'6789', binascii.crc_hqx(b'12345', 0xffff)))


class Seed:
    def __index__(self):
        return -12


for seed in (Seed(), (1 << 84) + 5, -(1 << 107) - 2, 2.5):
    try:
        print(binascii.crc_hqx(b'payload', seed))
    except TypeError as error:
        print(str(error))
