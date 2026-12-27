# Covers: stdlib.pickle.PickleBuffer
# Calls: stdlib.pickle.PickleBuffer.raw stdlib.pickle.PickleBuffer.release
import pickle
import io

for source in (b'ABCD', bytearray(b'abcd'), memoryview(b'abcd').cast('H')):
    buf = pickle.PickleBuffer(source)
    alias = memoryview(buf)
    print(type(alias).__name__, alias.format, bytes(alias), bytes(buf))
    view = buf.raw()
    print(type(view).__name__, view.readonly, view.format, view.shape, view.tobytes())
    if not view.readonly:
        view[0] = 90
        print(source)
    for inline in (False, True):
        seen = []

        def capture(value):
            seen.append(value)
            return inline

        stream = io.BytesIO()
        writer = pickle.Pickler(stream, 5, buffer_callback=capture)
        writer.dump([buf, buf])
        wire = stream.getvalue()
        print(list(wire), len(seen), seen[0] is buf)
        if inline:
            result = pickle.loads(wire)
        else:
            result = pickle.loads(wire, buffers=seen)
        print(result[0] is result[1], result[0] is buf, bytes(result[0]))
    print(buf.release(), buf.release(), view.tobytes(), bytes(alias))
    alias.release()
    view.release()
    for operation in (buf.raw, lambda: bytes(buf), lambda: memoryview(buf), lambda: pickle.dumps(buf, 5)):
        try:
            operation()
        except ValueError as error:
            print(str(error))

buf = pickle.PickleBuffer(memoryview(b'1234')[::2])
try:
    buf.raw()
except BufferError as error:
    print(str(error))
for protocol in (4, 5):
    try:
        pickle.dumps(buf, protocol)
    except pickle.PicklingError as error:
        print(str(error))

wire = b'\x80\x05\x97\x98.'
for buffers in (None, [], [bytearray(b'abc')], [b'abc']):
    try:
        result = pickle.Unpickler(io.BytesIO(wire), buffers=buffers).load()
        print(type(result).__name__, bytes(result), result is buffers[0])
        if isinstance(result, memoryview):
            buffers[0][0] = 88
            print(result.readonly, result.tobytes())
            result.release()
    except pickle.UnpicklingError as error:
        print(str(error))
try:
    pickle.dumps(b'abc', 4, buffer_callback=lambda x: True)
except ValueError as error:
    print(str(error))

saved = []
stream = io.BytesIO()
pickle.dump(pickle.PickleBuffer(b'wire'), stream, 5, buffer_callback=saved.append)
stream.seek(0)
print(list(stream.getvalue()), bytes(pickle.load(stream, buffers=saved)))
