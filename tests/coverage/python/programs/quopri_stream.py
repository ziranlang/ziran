# Covers: stdlib.quopri stdlib.io
from io import BytesIO
from quopri import *

message = b'Hello, =world=\r\n_\t\r\n' + bytes(range(256))
encoded = BytesIO()
print(encode(input=BytesIO(message), output=encoded, quotetabs=True, header=True))
print(encoded.getvalue() == encodestring(message, True, True))
encoded.seek(0)
dest = BytesIO()
print(decode(encoded, dest, header=True))
print(len(dest.getvalue()), dest.getvalue() == decodestring(encoded.getvalue(), True))
print(list(dest.getvalue()[-12:]))
