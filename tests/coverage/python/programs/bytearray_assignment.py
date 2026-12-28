# Covers: builtin.bytearray builtin.memoryview builtin.BufferError
for key, source in ((slice(1, 3), b'XYZ'), (slice(4, 1), [97, 98]),
                    (slice(None, None, 2), b'123'), (slice(None, None, -2), b'456'),
                    (slice(None, None, -3), b''), (slice(-3, None), range(2)),
                    (slice(None), (i for i in (0, 255, True)))):
    data = bytearray(b'abcdef')
    data[key] = source
    print(bytes(data), len(data))
data = bytearray(b'012345')
data[1:3] = data
print(bytes(data))
with memoryview(data) as view:
    data[::-1] = data
    print(bytes(view))
    with view[2:6] as part:
        data[1:5] = part
        print(bytes(part), bytes(view))
    try:
        data[:1] = b'ab'
    except BufferError as error:
        print(str(error), bytes(view))
for value in (b'x', 3, 'text', [1, -1], [3.5], None):
    try:
        data[::2] = value
    except (ValueError, TypeError) as error:
        print(type(error).__name__, str(error), bytes(data))
