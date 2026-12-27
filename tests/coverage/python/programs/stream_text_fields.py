# Covers: stdlib.io.TextIOWrapper stdlib.io.FileIO stdlib.io.BufferedRandom
# Reads: stdlib.io.BufferedRandom.closed stdlib.io.FileIO.closed stdlib.io.TextIOWrapper.buffer stdlib.io.TextIOWrapper.closed stdlib.io.TextIOWrapper.encoding stdlib.io.TextIOWrapper.errors stdlib.io.TextIOWrapper.line_buffering stdlib.io.TextIOWrapper.name stdlib.io.TextIOWrapper.newlines stdlib.io.TextIOWrapper.write_through
import io

raw = io.FileIO('letters', 'w+')
buffer = io.BufferedRandom(raw, 4)
with io.TextIOWrapper(buffer, encoding='utf-8', errors='strict') as stream:
    print(stream.name, stream.buffer is buffer, stream.closed, stream.encoding, stream.errors)
    print(stream.line_buffering, stream.write_through, stream.newlines)
    stream.write('a\rb\nc\r\nd')
    stream.reconfigure(line_buffering=True, write_through=True)
    print(stream.line_buffering, stream.write_through)
    stream.seek(0)
    print(repr(stream.read()), stream.newlines)
print(stream.closed, buffer.closed, raw.closed)
