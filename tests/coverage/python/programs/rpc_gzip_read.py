# Covers: stdlib.xmlrpc.client.GzipDecodedResponse stdlib.xmlrpc.client.gzip_encode stdlib.xmlrpc.client.BytesIO
# Calls: stdlib.xmlrpc.client.GzipDecodedResponse.read stdlib.xmlrpc.client.GzipDecodedResponse.read1 stdlib.xmlrpc.client.GzipDecodedResponse.readinto stdlib.xmlrpc.client.GzipDecodedResponse.readinto1 stdlib.xmlrpc.client.GzipDecodedResponse.peek stdlib.xmlrpc.client.GzipDecodedResponse.readline stdlib.xmlrpc.client.GzipDecodedResponse.readlines stdlib.xmlrpc.client.GzipDecodedResponse.seek stdlib.xmlrpc.client.GzipDecodedResponse.tell stdlib.xmlrpc.client.GzipDecodedResponse.rewind stdlib.xmlrpc.client.GzipDecodedResponse.readable stdlib.xmlrpc.client.GzipDecodedResponse.writable stdlib.xmlrpc.client.GzipDecodedResponse.seekable stdlib.xmlrpc.client.GzipDecodedResponse.isatty stdlib.xmlrpc.client.GzipDecodedResponse.close
import xmlrpc.client as rpc

source = rpc.BytesIO(rpc.gzip_encode(b'alpha\nbeta\ngamma\nlast'))
stream = rpc.GzipDecodedResponse(source)
print(stream.readable(), stream.writable(), stream.seekable(), stream.isatty())
print(stream.peek(2), stream.tell(), stream.read(2), stream.read1(4))
buf = bytearray(3)
print(stream.readinto(buf), bytes(buf), stream.readinto1(buf), bytes(buf))
print(stream.seek(-1, 1), stream.readline(2), stream.readlines())
print(stream.rewind(), stream.tell(), stream.readlines(7), stream.read())
print(stream.seek(-4, 2), stream.read(), stream.close(), stream.close())
print(stream.closed, stream.io.closed, source.closed)
