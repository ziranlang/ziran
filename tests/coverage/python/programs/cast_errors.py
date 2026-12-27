# Covers: builtin.memoryview builtin.bytearray
# Calls: builtin.memoryview.cast builtin.memoryview.release
base = memoryview(bytearray(8))
for fmt, shape in [('B', [3, 2]), ('B', [0]), ('i', ['x']), ('B', None), ('h', [1] * 65)]:
    try:
        base.cast(fmt, shape)
    except (TypeError, ValueError) as exc:
        print(type(exc).__name__, exc)
for source, fmt in [(base[1:], 'H'), (base, '2B'), (base, '<H'), (base, b'B'),
                    (base[::2], 'B'), (base.cast('I'), 'f')]:
    try:
        source.cast(fmt)
    except (TypeError, ValueError) as exc:
        print(type(exc).__name__, exc)
for fmt, value in [('b', 128), ('B', -1), ('H', 0.5), ('q', 2**63), ('e', 65520),
                   ('c', b''), ('c', 42), ('f', '1.0')]:
    try:
        base.cast(fmt)[0] = value
    except (TypeError, ValueError) as exc:
        print(type(exc).__name__, exc)
print(base.tobytes())
base.release()
try:
    base.cast('B')
except ValueError as exc:
    print(exc)
