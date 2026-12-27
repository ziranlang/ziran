# Covers: stdlib.io.IOBase stdlib.io.RawIOBase stdlib.io.BufferedIOBase stdlib.io.TextIOBase
# Reads: stdlib.io.BufferedIOBase.closed stdlib.io.IOBase.closed stdlib.io.RawIOBase.closed stdlib.io.TextIOBase.closed stdlib.io.TextIOBase.encoding stdlib.io.TextIOBase.errors stdlib.io.TextIOBase.newlines
import io

for item in (io.IOBase(), io.RawIOBase(), io.BufferedIOBase(), io.TextIOBase()):
    print(type(item).__name__, item.closed)
    with item as current:
        print(current is item, item.closed)
    print(item.closed)
text = io.TextIOBase()
print(text.encoding, text.errors, text.newlines)
text.close()
print(text.encoding, text.errors, text.newlines)
