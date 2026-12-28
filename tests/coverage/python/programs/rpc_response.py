# Covers: stdlib.xmlrpc.client.Transport stdlib.xmlrpc.client.SafeTransport
# Calls: stdlib.xmlrpc.client.Transport.getparser stdlib.xmlrpc.client.SafeTransport.getparser stdlib.xmlrpc.client.Transport.parse_response stdlib.xmlrpc.client.SafeTransport.parse_response
import xmlrpc.client as rpc


class Encoded:
    def __init__(self, data):
        self.stream = rpc.BytesIO(rpc.gzip_encode(data))

    def getheader(self, name, default):
        return 'gzip' if name == 'Content-Encoding' else default

    def read(self):
        return self.stream.read()


binary = rpc.dumps((b'\xff\x00',), methodresponse=True).encode()
large = rpc.dumps((['π' * 1800, True, 0],), methodresponse=True).encode()
fault = rpc.dumps(rpc.Fault(3, 'rejected <&>')).encode()
for transport in (rpc.Transport(), rpc.SafeTransport(use_builtin_types=True)):
    transport.verbose = False
    parser, reader = transport.getparser()
    parser.feed(binary[:23])
    parser.feed(binary[23:])
    parser.close()
    value, = reader.close()
    print(type(value).__name__, bytes(value) if isinstance(value, bytes) else value.data)
    for source in (rpc.BytesIO(large), Encoded(large)):
        row, = transport.parse_response(response=source)
        print(len(row[0]), row[0] == 'π' * 1800, row[1:])
    try:
        transport.parse_response(rpc.BytesIO(fault))
    except rpc.Fault as error:
        print(error.faultCode, error.faultString)
    transport.verbose = True
    stream = rpc.BytesIO(rpc.dumps((42,), methodresponse=True).encode())
    print(transport.parse_response(stream), stream.closed, stream.read())
