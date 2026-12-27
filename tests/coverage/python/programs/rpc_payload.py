# Covers: stdlib.xmlrpc.client.gzip_encode stdlib.xmlrpc.client.gzip_decode stdlib.xmlrpc.client.gzip
import xmlrpc.client as rpc

for data in (b'', b'a', b'a' * 8193, bytes(range(256))):
    packed = rpc.gzip_encode(data)
    print(rpc.gzip.decompress(packed) == data, rpc.gzip_decode(packed) == data)
    for limit in (0, len(data)-1, len(data), len(data)+1, -1):
        try:
            print(limit, rpc.gzip_decode(packed, max_decode=limit) == data)
        except ValueError as error:
            print(limit, str(error))
a = rpc.gzip_encode(b'a')
b = rpc.gzip_encode(b'b')
for data in (a + b, a + b'\x00' + b, b'', b'bad', b'\x1f\x8b'):
    for limit in (1, 2):
        try:
            print(rpc.gzip_decode(data, limit))
        except (ValueError, EOFError) as error:
            print(type(error).__name__, str(error))
