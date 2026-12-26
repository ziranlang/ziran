# Covers: stdlib.struct stdlib.struct.Struct stdlib.struct.calcsize stdlib.struct.error stdlib.struct.iter_unpack stdlib.struct.pack stdlib.struct.pack_into stdlib.struct.unpack stdlib.struct.unpack_from
import struct
print(struct.unpack('<q', b'\xff\xff\xff\xff\xff\xff\xff\x7f'), struct.unpack('<Q', b'\xff' * 8), struct.pack('<Q', 2**64 - 1), struct.pack('>q', -2**63), struct.unpack('<q', b'\x01' + b'\x00' * 7))
for f, *v in (('<i', 2.5), ('<B', 300), ('<b', -200), ('<h', 40000), ('<H', -1), ('<I', -1), ('<i', 2**31), ('<q', 2**63), ('<Q', -1), ('<f', 1e40), ('<e', 1e6), ('<i', 'a'), ('<ii', 1), ('<i', 1, 2), ('<c', 'a'), ('<s', 'a'), ('<z', 1), ('B', 300), ('b', 200), ('h', 40000), ('H', -1), ('i', 2**40), ('I', -1), ('q', 2**70), ('<d', 'a'), ('<?', []), ('<3s', b'a'), ('<bi', 1, 2), ('bi', 1, 2), ('bq', 1, 2), ('l', 5), ('n', 5), ('bxh', 1, 2), ('0i',), ('<2h', 1, 2), ('<i', True)):
    try: print(f, struct.pack(f, *v), struct.calcsize(f))
    except Exception as e: print(f, type(e).__name__, e, isinstance(e, struct.error))
for f, b in (('<i', b'a'), ('<2i', b'a' * 4), ('i', b'abcd'), ('bi', b'abcdefgh'), ('l', b'a' * 8), ('3s2x', b'hello'), ('5p', b'\x02hell'), ('?', b'\2'), ('c', b'x')):
    try: print(f, struct.unpack(f, b))
    except Exception as e: print(f, type(e).__name__, e)
try: struct.unpack_from('<i', b'abcdef', 4)
except struct.error as e: print(e)
print(struct.unpack_from('<h', b'abcdef', -2), list(struct.iter_unpack('<h', b'abcd')), struct.Struct('<i').size, struct.Struct('<i').format, struct.Struct('<i'))
b = bytearray(8); struct.pack_into('<i', b, 2, 77); print(b)
print(struct.error.__name__, issubclass(struct.error, Exception), repr(struct.error('a')))
try: struct.pack('i')
except Exception as e: print(repr(e), e.args)
