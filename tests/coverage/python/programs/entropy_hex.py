# Covers: builtin.bytes builtin.bytearray builtin.ValueError builtin.TypeError
for read in (bytes.fromhex, bytearray.fromhex):
    for text in ('', '  ', 'aA bb\nCc\r00\tFf', '01\f02\v03', 'f', '0 1', '0z', 'xxé', '00🐍'):
        try:
            data = read(text)
            print(type(data).__name__, list(data))
        except ValueError as exc:
            print(str(exc))
    for wrong in (b'aa', 1, None, ['ab']):
        try:
            read(wrong)
        except TypeError as exc:
            print(str(exc))
arr = bytearray.fromhex('ff 00')
arr[0] = 41
print(list(arr))
