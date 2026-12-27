# Covers: builtin.memoryview builtin.bytearray
# Calls: builtin.memoryview.cast builtin.memoryview.tobytes builtin.memoryview.tolist
for fmt, value in [('b', -128), ('B', 255), ('c', b'Z'), ('?', True), ('h', -200),
                   ('H', 512), ('i', -1000), ('I', 2**32 - 1), ('l', -(2**63)),
                   ('L', 2**64 - 1), ('q', -2**60), ('Q', 2**60 + 1), ('P', -1),
                   ('n', -1), ('N', 2**63), ('e', -0.5), ('f', 3.25), ('d', -0.0)]:
    raw = memoryview(bytearray(8))
    view = raw.cast(format=fmt)
    view[-1] = value
    print(bytes(view), bytes(view[::-1]))
    print(view.format, view.shape, view.strides, view.tolist(), raw.tobytes())
    print(view[::-1].tolist(), view[::-1].tobytes(), view.cast('B').tolist())
scalar = memoryview(bytearray(4)).cast('i', [])
scalar[()] = 1234
print(scalar.ndim, scalar.shape, scalar.strides, scalar[()], scalar.tolist())
try:
    len(scalar)
except TypeError as exc:
    print(exc)
