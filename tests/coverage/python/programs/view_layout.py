# Covers: builtin.memoryview builtin.bytearray
# Reads: builtin.memoryview.c_contiguous builtin.memoryview.contiguous builtin.memoryview.f_contiguous builtin.memoryview.ndim builtin.memoryview.shape builtin.memoryview.strides builtin.memoryview.suboffsets
for data in (b'', b'x', bytearray(b'abcdef')):
    base = memoryview(data)
    for part in (base, base[::2], base[::-1], base[1:1:3], base[2:3:4], base[::2][::-1]):
        print(part.tolist(), part.ndim, part.shape, part.strides, part.suboffsets)
        print(part.contiguous, part.c_contiguous, part.f_contiguous, part.obj is data)
        part.release()
    for name in ('format', 'itemsize', 'nbytes', 'readonly', 'obj', 'shape', 'strides',
                 'ndim', 'suboffsets', 'contiguous', 'c_contiguous', 'f_contiguous'):
        try:
            print(getattr(base, name))
        except ValueError as error:
            print(name, str(error))
view = memoryview(b'abc')
try:
    view.readonly = False
except AttributeError as error:
    print(str(error))
print(view.readonly)
