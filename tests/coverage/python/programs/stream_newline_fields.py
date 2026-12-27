# Covers: stdlib.io.IncrementalNewlineDecoder
# Reads: stdlib.io.IncrementalNewlineDecoder.newlines
import io

dec = io.IncrementalNewlineDecoder(None, False)
for part in ('\n', '\r\n', '\r', 'rest'):
    print(repr(dec.decode(part)), repr(dec.newlines))
