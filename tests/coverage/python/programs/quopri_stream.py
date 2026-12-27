# Covers: stdlib.quopri stdlib.io
# Calls: stdlib.quopri.decode stdlib.quopri.encode
import quopri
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

stream = BytesIO()
quopri.encode(BytesIO(b'a b=c\t\n'), stream, quotetabs=True)
print(stream.getvalue())
stream.seek(0)
plain = BytesIO()
quopri.decode(stream, plain)
print(plain.getvalue())
