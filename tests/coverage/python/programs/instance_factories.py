# Covers: builtin.getattr builtin.hasattr builtin.int.from_bytes builtin.bool.from_bytes builtin.float.fromhex builtin.str.maketrans builtin.bytes.maketrans builtin.bytearray.maketrans builtin.bytes.fromhex builtin.bytearray.fromhex
# An instance must bind the factory to its class, never pass itself as data.
for value in (False, True, -3, 99):
    saved = value.from_bytes
    direct = bool.from_bytes if isinstance(value, bool) else int.from_bytes
    for raw in (b'\x00', b'\x01\x02', b'\x80'):
        print(saved(raw, 'little'), getattr(value, 'from_bytes')(raw),
              value.from_bytes(raw, 'big'), direct(raw, 'little'))

number = 2.5
parse = number.fromhex
for text in ('0x1.2p+3', '-0x1.fp-1'):
    print(parse(text), getattr(number, 'fromhex')(text), float.fromhex(text))

for value in (b'old', bytearray(b'old')):
    parse = value.fromhex
    table = getattr(value, 'maketrans')
    data = parse('41 42 43')
    print(type(data).__name__, data, getattr(value, 'fromhex')('00 ff'), value)
    print(data.translate(table(b'AC', b'ca')), value.maketrans(b'B', b'b')[66])
    try:
        parse('xx')
    except ValueError as error:
        print(type(error).__name__)

print(bytes.fromhex('01 23'), bytearray.fromhex('45 67'))
print(bytes.maketrans(b'a', b'b')[97], bytearray.maketrans(b'b', b'a')[98])
for table in (str.maketrans, ''.maketrans, getattr('data', 'maketrans')):
    print('abc'.translate(table('ac', 'zx')))


class Custom:
    def fromhex(self, data):
        return data[::-1]


for obj in (Custom(), 1, False, 1.5, b'a', 'b'):
    print(hasattr(obj, 'fromhex'), hasattr(obj, 'from_bytes'), hasattr(obj, 'maketrans'))
print(Custom().fromhex('user'))
