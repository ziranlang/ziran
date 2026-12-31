# Covers: stdlib.marshal
import io
import marshal
import struct


# Exercise both reference flags independently of the writer's choice of slots.
for count in (15, 16, 255, 256, 257, 512):
    for tag in (b'i', b'\xe9'):
        records = b''.join(tag + struct.pack('<i', 1000 - i) for i in range(count))
        last = b'r' + struct.pack('<i', count - 1) if tag == b'\xe9' else b'N'
        for kind in (b'[', b'('):
            packet = kind + struct.pack('<i', count + 1) + records + last
            result = marshal.loads(packet + b'end')
            file = io.BytesIO(packet + b'end')
            print(len(result), result[0], result[-2:], marshal.load(file) == result, file.read())
            for cut in (1, 3, len(last) + 1):
                try:
                    marshal.loads(packet[:-cut])
                except EOFError as error:
                    print(str(error))

for version in range(5):
    shared = ['tail']
    seq = list(range(256)) + [shared, False, -2**31, 2**31, shared]
    if version >= 3:
        seq.append(seq)
    result = marshal.loads(marshal.dumps(seq, version))
    print(result[:261] == seq[:261], result[256] is result[260], result[-1] is result)
