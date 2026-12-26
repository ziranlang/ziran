# Covers: builtin.memoryview builtin.bytearray
# Calls: builtin.memoryview.hex builtin.memoryview.release builtin.memoryview.tobytes builtin.memoryview.tolist builtin.memoryview.toreadonly
data = bytearray(b'abcdef')
base = memoryview(data)
part = base[::-2]
readonly = part.toreadonly()
part.release()
base.release()
data[3] = 90
for view in (readonly[1:], memoryview(readonly), readonly.toreadonly(), readonly):
    print(view is readonly, view.obj is data, view.readonly, view.tolist(), view.tobytes(), view.hex(":", 2))
    try:
        view[0] = 65
    except TypeError as error:
        print(str(error))
    try:
        data.append(70)
    except BufferError:
        print('exported')
    view.release()
data.append(70)
print(list(data))
try:
    readonly.toreadonly()
except ValueError as error:
    print(str(error))
for fn in (lambda: readonly.toreadonly(1), lambda: readonly.toreadonly(value=2)):
    try:
        fn()
    except TypeError as error:
        print(str(error))
