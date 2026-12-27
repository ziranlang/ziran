# Covers: stdlib.base64.decode stdlib.base64.decodebytes stdlib.base64.encode stdlib.base64.encodebytes
import base64
import io

for size in (0, 1, 56, 57, 58, 114, 120):
    payload = bytes(range(size))
    encoded = base64.encodebytes(payload)
    print(size, encoded, base64.decodebytes(encoded) == payload)
    source = io.BytesIO(payload)
    target = io.BytesIO()
    print(base64.encode(source, target), source.tell(), target.getvalue() == encoded)
    target.seek(0)
    decoded = io.BytesIO()
    print(base64.decode(target, decoded), decoded.getvalue() == payload, decoded.tell())
