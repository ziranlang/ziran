# Covers: stdlib.struct.Struct stdlib.struct.calcsize
# Reads: stdlib.struct.Struct.format stdlib.struct.Struct.size
import struct

for fmt in ('', '0i', '<B3xHI', '!2hi', b'>3s?'):
    layout = struct.Struct(fmt)
    print(repr(layout.format), layout.size, layout.size == struct.calcsize(fmt))
