# Covers: builtin.sorted builtin.bytes
items = [b'q2', b'q1', b'.file', b'other', b'\xff', b'\0', b'', bytes([10]), bytes([2]), b'Q', b'q']
print(sorted(items))
print(sorted([(2, 8), (2, 10), (2, 1), (2,), (10,), (1,)]))
print(sorted([[1, 9], [1], [1, 10], [10], [2]]))
for a, b in [(b'\x02', b'\n'), (b'a', b'aa'), (b'x', b'x'), ((1, 9), (1, 11)), ([2], [1, 4])]:
    print(a < b, a <= b, a == b, a > b, a >= b)
seen = []
def key(x):
    seen.append(x)
    return len(x)
print(sorted(items, key=key, reverse=True), seen == items)
seen = []
original = items.copy()
items.sort(key=key, reverse=True)
print(items, seen == original)

for call in [lambda: [] < (), lambda: b'x' >= 'a', lambda: sorted([1, '2']),
             lambda: [1] < [None], lambda: items.sort(None), lambda: sorted(items, missing=True)]:
    try:
        print(call())
    except TypeError as error:
        print(type(error).__name__)
print(bytearray(b'\2') < b'\x0b', b'\x0b' > bytearray(b'\2'), b'one' == bytearray(b'one'))
print({1} < {1, 2}, {2} >= {1}, {1} <= {1})

values = [3, 2, 4, 1, 5]
def change_list(v):
    if not values:
        values.append(100)
    return v % 2
try:
    values.sort(key=change_list)
except ValueError as error:
    print(str(error), values)
try:
    sorted([1, '2'])
except TypeError as error:
    print(str(error))
