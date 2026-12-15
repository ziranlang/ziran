# Covers: Constant Pow LShift RShift Mult FloorDiv Mod builtin.hash
n = (1 << 80) + 3
print(2**100, n, n >> 68, 123456789123456789 * 123456789)
print(-n // 13, -n % 13)

for n in (True, False, 0, -1, 42, 1 << 90, -1.5, 0.125, None, (), (1, 2, -3),
          2 + 3j, -0.25j, frozenset(), frozenset([10, -30, 8, 8])):
    print(hash(n))

class Key:
    def __hash__(self):
        return -1

print(hash(Key()))
try:
    hash(([],))
except TypeError:
    print('unhashable')
print(hash('ZX') == hash('Z' + 'X'), hash(b'ZX') == hash(bytes([90, 88])))
