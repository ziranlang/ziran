# Covers: stdlib.base64 stdlib.struct
# Calls: stdlib.base64.b64decode stdlib.base64.b64encode
import base64
import struct

packed = struct.pack('>HI', 7, 1024)
text = base64.b64encode(packed)
print(list(text), struct.unpack('>HI', base64.b64decode(text)))
