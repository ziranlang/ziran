# Covers: stdlib.xmlrpc.client.Transport.accept_gzip_encoding stdlib.xmlrpc.client.Transport.encode_threshold stdlib.xmlrpc.client.Transport.user_agent stdlib.xmlrpc.client.SafeTransport.accept_gzip_encoding stdlib.xmlrpc.client.SafeTransport.encode_threshold stdlib.xmlrpc.client.SafeTransport.user_agent
# Calls: stdlib.xmlrpc.client.Transport stdlib.xmlrpc.client.SafeTransport stdlib.xmlrpc.client.Transport.get_host_info stdlib.xmlrpc.client.SafeTransport.get_host_info stdlib.xmlrpc.client.Transport.send_headers stdlib.xmlrpc.client.SafeTransport.send_headers stdlib.xmlrpc.client.Transport.send_content stdlib.xmlrpc.client.SafeTransport.send_content stdlib.xmlrpc.client.Transport.close stdlib.xmlrpc.client.SafeTransport.close
import xmlrpc.client as rpc


class Message:
    def __init__(self):
        self.headers = []

    def putheader(self, key, value):
        self.headers.append((key, value))

    def endheaders(self, data):
        size = self.headers.pop()
        print(self.headers, size == ('Content-Length', str(len(data))))
        if ('Content-Encoding', 'gzip') in self.headers:
            data = rpc.gzip_decode(data)
        print(rpc.loads(data))


print(rpc.Transport.accept_gzip_encoding, rpc.Transport.encode_threshold, rpc.Transport.user_agent)
print(rpc.SafeTransport.accept_gzip_encoding, rpc.SafeTransport.encode_threshold, rpc.SafeTransport.user_agent)
headers = [('X-Tag', 'first'), ('X-Tag', 'second')]
plain = rpc.Transport(headers=headers)
secure = rpc.SafeTransport(headers=headers, context=None)
headers.clear()
print(secure.context, isinstance(secure, rpc.Transport), type(plain).__module__)
body = rpc.dumps(('π<&', 12), methodname='sample.write').encode()
for transport in (plain, secure):
    print(type(transport).__name__, transport._headers, transport.close())
    for host in ('localhost:8080', '@[::1]', 'a%20b%3Ac@host', 'a@b@host',
                 ('%ff%C3%A9@host', {'label': 'kept'}), 'x' * 90 + '@host'):
        print(transport.get_host_info(host=host))
    for threshold in (None, len(body), len(body) - 1, 0):
        transport.encode_threshold = threshold
        message = Message()
        print(transport.send_headers(message, transport._headers))
        print(transport.send_content(connection=message, request_body=body))
    print(transport.close())
