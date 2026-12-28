# Covers: stdlib.marshal
import io
import marshal

values = (None, True, False, StopIteration, Ellipsis, -2**31, 2**31, 2**77 + 3,
          -2**65, 1.25, 0.1, 2-3j, 'A😀é', b'xyz', 'abc', '\ud800\udfff',
          (2, -4), [3, 1.25], {1: b'a', 2: None}, {10, 2, -1}, frozenset([8, 5]))
print(marshal.version)
for version in range(5):
    for value in values:
        raw = marshal.dumps(value, version, allow_code=False)
        result = marshal.loads(raw + b'trailing', allow_code=False)
        print(version, type(value).__name__, type(result) is type(value), result == value)
        if version < 3:
            print(raw.hex())
    stream = io.BytesIO()
    for value in (bytearray(b'abc'), memoryview(b'def')):
        print(marshal.dump(value, stream, version))
    stream.seek(0)
    print(marshal.load(stream), marshal.load(stream), stream.read())
