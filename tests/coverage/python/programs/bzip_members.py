# Covers: stdlib.bz2
import bz2


for level in range(1, 10):
    raw = bytes(range(32)) + b'a' * (level * 4) + b'\x00\xff' * 5
    data = bz2.compress(data=raw, compresslevel=level)
    print(data[:4], bz2.decompress(bytearray(data)) == raw)
empty = bz2.compress(b'')
left = bz2.compress(bytearray(b'first '), 1)
right = bz2.compress(memoryview(b'second'), 9)
print(empty.hex(), bz2.decompress(b''), bz2.decompress(empty))
print(bz2.decompress(memoryview(left + empty + right)))
print(bz2.decompress(left + b'ignored suffix'))
print(bz2.decompress(right + b'x'))
print(bz2.decompress(left + right + empty + left))
