# Covers: stdlib.io.StringIO stdlib.io.BytesIO
# Reads: stdlib.io.BytesIO.closed stdlib.io.StringIO.closed stdlib.io.StringIO.encoding stdlib.io.StringIO.errors stdlib.io.StringIO.line_buffering stdlib.io.StringIO.newlines
import io

text = io.StringIO('a\nb\rc\r\n')
print(text.closed, text.encoding, text.errors, text.line_buffering, text.newlines)
print(text.read(), text.newlines)
text.close()
print(text.closed, text.encoding, text.errors)
try:
    print(text.line_buffering)
except ValueError as error:
    print(str(error))
try:
    print(text.newlines)
except ValueError as error:
    print(str(error))
binary = io.BytesIO(b'data')
print(binary.closed)
binary.close()
print(binary.closed)
