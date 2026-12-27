# Covers: builtin.memoryview builtin.bytearray stdlib.struct.pack_into stdlib.struct.unpack_from
# Calls: builtin.memoryview.cast builtin.memoryview.release builtin.memoryview.toreadonly builtin.memoryview.tolist builtin.memoryview.tobytes
import struct

data = bytearray(b'[' + bytes(range(16)) + b']')
base = memoryview(data)
part = base[1:-1]
words = part.cast('@h', shape=[2, 4])
part.release()
base.release()
print(words.format, len(words), words.ndim, words.shape, words.strides, words.itemsize, words.nbytes)
print(words.obj is data, words.c_contiguous, words.f_contiguous, words[1, -1], words.tolist())
words[-1, 0] = -32768
print(struct.pack_into('<H', words, 14, 65535), struct.unpack_from('>H', words, 8))
print(words.tobytes(), words.tobytes('F'), words.tobytes(order='A'))
back = words[::-1]
flat = words.cast('B')
readonly = words.toreadonly()
words.release()
print(readonly.readonly, readonly.format, readonly.tolist(), back.strides, back.tolist())
flat[3] = 255
print(back[-1, 1], readonly[0, 1], data)
try:
    readonly[0, 0] = 0
except TypeError as exc:
    print(exc)
back.release()
flat.release()
try:
    data.append(42)
except BufferError:
    print('pinned by readonly')
readonly.release()
data.append(42)
print(data)
