# Covers: stdlib.base64.b16decode stdlib.base64.b16encode stdlib.base64.b32decode stdlib.base64.b32encode stdlib.base64.b32hexdecode stdlib.base64.b32hexencode stdlib.base64.standard_b64decode stdlib.base64.standard_b64encode stdlib.base64.urlsafe_b64encode
import base64

for data in (b'', b'f', b'fo', b'foo', b'foob', b'fooba', b'foobar', b'\x00\xff\xfb\xef\x7f\x80'):
    hexed = base64.b16encode(data)
    plain = base64.b32encode(data)
    extended = base64.b32hexencode(data)
    padded = base64.standard_b64encode(data)
    url = base64.urlsafe_b64encode(data)
    print(data, hexed, plain, extended, padded, url)
    print(base64.b16decode(hexed), base64.b32decode(plain), base64.b32hexdecode(extended))
    print(base64.standard_b64decode(padded), base64.urlsafe_b64decode(url))
