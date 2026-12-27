# Covers: builtin.bytearray builtin.memoryview builtin.BufferError Delete
for key in (0, -1, slice(None, 2), slice(-2, None), slice(None, None, -1),
            slice(1, 9, 3), slice(8, 0, -2), slice(4, 3), slice(None, None, 10**15)):
    data = bytearray(b'0123456789')
    alias = data
    del data[key]
    data.append(65)
    print(bytes(alias), len(data))

data = bytearray(b'abcdef')
with memoryview(data) as view:
    del data[3:3]
    try:
        del data[::2]
    except BufferError as error:
        print(str(error), bytes(view))
del data[1::2]
print(bytes(data))
for key in (-4, 3, slice(None, None, 0), 1.5, 'x'):
    try:
        del data[key]
    except (IndexError, ValueError, TypeError) as error:
        print(type(error).__name__, str(error))
