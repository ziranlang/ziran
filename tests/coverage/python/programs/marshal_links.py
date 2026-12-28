# Covers: stdlib.marshal
import io
import marshal

shared = [4, 'name']
recursive = {'left': shared, 'right': shared}
recursive['self'] = recursive
cycle = ([],)
cycle[0].append(cycle)
for version in (3, 4):
    for item in (0, 1.25, 2**90, 2-3j, b'hi', '😀', [1, 2], (1, 2)):
        print(marshal.dumps(item, version).hex())
    decoded = marshal.loads(marshal.dumps(recursive, version))
    print(decoded['left'], decoded['left'] is decoded['right'], decoded['self'] is decoded)
    decoded = marshal.loads(marshal.dumps(cycle, version))
    print(decoded[0][0] is decoded)
    for value in ('x' * 255, 'y' * 256, tuple(range(256)), list(range(300))):
        print(len(value), marshal.loads(marshal.dumps(value, version)) == value)
for raw in (b'', b'0', b'?', b'c', b'i\0', b'z', b'r\0\0\0\0', b'l\1\0\0\0\0\0',
            b's\xff\xff\xff\xff', b'[\1\0\0\0' + b'0', b'l\1\0\0\0\xff\xff'):
    for reader, data in ((marshal.loads, raw), (marshal.load, io.BytesIO(raw))):
        try:
            reader(data, allow_code=False)
        except (ValueError, EOFError, TypeError) as error:
            print(type(error).__name__, str(error))
for item, version in ((object(), 4), (recursive, 2)):
    try:
        marshal.dumps(item, version)
    except ValueError as error:
        print(str(error))

# CPython 3.13.5 emits interned field names and can omit the reference bit
# for unshared values. Reading independent records also checks slot numbers.
for record in (
    'fbf4050000006669727374db05000000e901000000f504000000f09fa49de7000000000000f43f'
    '6c070000000100000000000000000000000100f303000000726177f4060000007365636f6e64'
    '7202000000f40400000073656c66720000000030',
    'fbda056669727374db05000000e901000000f504000000f09fa49de7000000000000f43f'
    '6c070000000100000000000000000000000100f303000000726177da067365636f6e64'
    '7202000000da0473656c66720000000030',
):
    decoded = marshal.loads(bytes.fromhex(record), allow_code=False)
    print(decoded['first'], decoded['first'] is decoded['second'], decoded['self'] is decoded)
