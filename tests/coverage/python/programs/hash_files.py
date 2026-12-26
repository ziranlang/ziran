# Covers: stdlib.hashlib stdlib.io stdlib.hmac builtin.open
# Calls: stdlib.hashlib.file_digest
from hashlib import file_digest, sha256
from io import BytesIO
import hmac

stream = BytesIO(b'abcdefghij')
stream.seek(4)
mac = hmac.new(b'key', digestmod=sha256)
print(file_digest(stream, lambda: mac) is mac, stream.tell(), mac.hexdigest())
with open('payload.dat', 'wb') as f:
    f.write(bytes(range(129)))
with open('payload.dat', 'rb') as f:
    f.read(7)
    print(file_digest(f, 'sha1', _bufsize=17).hexdigest(), f.closed)
