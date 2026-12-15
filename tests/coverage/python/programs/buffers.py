# Covers: builtin.bytearray builtin.memoryview
data = bytearray(b'ABCD')
data.append(69)
view = memoryview(data)
part = view[1:5:2]
part[-1] = 90
print(list(data), list(data[::-1]), part.tolist(), bytes(part))
print(view.readonly, view.nbytes, view.format, view.obj is data)
try:
    data.append(70)
except BufferError:
    print('buffer in use')
part.release()
view.release()
data.append(70)
print(len(data), data[-1], isinstance(data, bytearray))
fixed = memoryview(b'abc')
print(fixed.tobytes(), fixed.readonly)
try:
    fixed[1] = 0
except TypeError:
    print('immutable')
try:
    data[0] = 256
except ValueError:
    print('byte range')

import base64
with memoryview(data) as current:
    print(base64.b64encode(current), current[0])
try:
    print(len(current))
except ValueError:
    print('released')
