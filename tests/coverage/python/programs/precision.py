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
print([repr(x) for x in (1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22, 1e23, 1.0000000000000001e23)])
print([repr(x) for x in (-1543204237181493.0, -1.543204237181493e16, -1.5432042371814928e19, -1.543204237181493e22)])
print(repr(1e-4), repr(9.999e-5), repr(1.5e-5), repr(1e-7), repr(5e-324), repr(2.2250738585072014e-308))
print(repr(1.7976931348623157e308), repr(0.1 + 0.2), repr(1e16 - 1), repr(123456789012345678.0), str(-0.0))
