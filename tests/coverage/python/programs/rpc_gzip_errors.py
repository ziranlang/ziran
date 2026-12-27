# Covers: stdlib.xmlrpc.client.GzipDecodedResponse stdlib.xmlrpc.client.gzip_encode stdlib.xmlrpc.client.BytesIO
# Calls: stdlib.xmlrpc.client.GzipDecodedResponse.write stdlib.xmlrpc.client.GzipDecodedResponse.writelines stdlib.xmlrpc.client.GzipDecodedResponse.fileno stdlib.xmlrpc.client.GzipDecodedResponse.detach stdlib.xmlrpc.client.GzipDecodedResponse.truncate stdlib.xmlrpc.client.GzipDecodedResponse.flush
import xmlrpc.client as rpc

response = rpc.BytesIO(rpc.gzip_encode(b'payload'))
with rpc.GzipDecodedResponse(response) as stream:
    print(stream.flush())
    for op in (lambda: stream.write(b'x'), lambda: stream.writelines([b'x']),
               lambda: stream.fileno(), lambda: stream.detach(), lambda: stream.truncate()):
        try:
            op()
        except OSError as error:
            print(type(error).__name__, error.args)
print(stream.io.closed, response.closed)
