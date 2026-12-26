# Covers: builtin.slice builtin.range builtin.property builtin.memoryview
# Reads: builtin.memoryview.format builtin.memoryview.itemsize builtin.memoryview.nbytes builtin.memoryview.obj builtin.memoryview.readonly builtin.property.fdel builtin.property.fget builtin.property.fset builtin.range.start builtin.range.step builtin.range.stop builtin.slice.start builtin.slice.step builtin.slice.stop
"""Read the live state of builtin descriptors on contrasting instances."""
for span in (range(8, 0, -2), range(3), slice(None, 4), slice(5, None, -1)):
    print(span.start, span.stop, span.step)


def read(x):
    return x


def write(x, value):
    x.value = value


def clear(x):
    del x.value


for field in (property(), property(read, write, clear)):
    print(field.fget is read, field.fset is write, field.fdel is clear)
for data in (b'hello', bytearray(b'abc')):
    view = memoryview(data)
    print(view.obj is data, view.readonly, view.nbytes, view.itemsize, view.format)
    view.release()
