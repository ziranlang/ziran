# Covers: builtin.bytearray builtin.memoryview builtin.BufferError Delete
values = bytearray(b'abc')
with memoryview(values) as view:
    for value in (65, -1, 256, 'x'):
        try:
            values.append(value)
        except (BufferError, ValueError, TypeError) as error:
            print(type(error).__name__, str(error), bytes(view))

# Delete through either direction, including a large tail which is preserved
# across repeated edits through the same object.
for step in (1, -1):
    data = bytearray(bytes(range(256)) * 128)
    alias = data
    for i in range(16):
        if step > 0:
            del data[8:1032]
        else:
            del data[1031:7:-1]
    print(len(alias), bytes(alias[:16]), bytes(alias[-8:]))
    del data[:-4]
    data.append(65)
    print(bytes(alias))
