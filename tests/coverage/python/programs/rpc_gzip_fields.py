# Covers: stdlib.xmlrpc.client.GzipDecodedResponse stdlib.xmlrpc.client.GzipDecodedResponse.myfileobj stdlib.xmlrpc.client.BytesIO stdlib.gzip.compress
# Reads: stdlib.xmlrpc.client.GzipDecodedResponse.closed stdlib.xmlrpc.client.GzipDecodedResponse.mtime
import gzip
import xmlrpc.client as rpc

print(rpc.GzipDecodedResponse.myfileobj is None)
source = rpc.BytesIO(gzip.compress(b'first', mtime=111) + gzip.compress(b'last', mtime=222))
with rpc.GzipDecodedResponse(source) as stream:
    print(isinstance(stream, gzip.GzipFile), stream.myfileobj is None, stream.closed, stream.io.closed)
    print(stream.mtime, stream.read(5), stream.mtime, stream.read(), stream.mtime)
print(stream.closed, stream.io.closed, source.closed)
