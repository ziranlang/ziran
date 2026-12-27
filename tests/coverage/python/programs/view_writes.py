# Covers: builtin.memoryview builtin.bytearray
# Calls: builtin.memoryview.cast builtin.memoryview.release builtin.memoryview.tobytes
buf = bytearray(b'abcdefgh')
v = memoryview(buf)
v[1:6] = v[2:7]
print(buf)
v[::2] = v[1::2]
print(buf)
v[::-1] = v
print(buf)
v[1::3] = bytearray(b'123')
print(buf)
v[:0] = b''
v[::2][::-1] = b'wxyz'
print(v.tobytes())
w = v.cast('H')
w[::2] = w[1::2]
print(buf)
w[1:] = w[:-1]
print(buf)
released = memoryview(buf)
released.release()
for dst, src in ((v, b'bad'), (v, 4), (v, [1, 2]), (v, w), (w, b'12345678'),
                 (v, v.cast('b')), (v, v.cast('@B')), (v, released), (released, v),
                 (v.cast('B', [2, 4]), v), (v, v.cast('B', [2, 4])),
                 (memoryview(b'abc'), b'xyz'), (v[:1].cast('B', []), b'1')):
    try:
        dst[:] = src
        print('assigned', dst.tobytes())
    except (TypeError, ValueError, NotImplementedError) as e:
        print(type(e).__name__, str(e))
print(buf)
