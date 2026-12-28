# Covers: stdlib.xmlrpc.client.Transport stdlib.xmlrpc.client.SafeTransport
# Calls: stdlib.xmlrpc.client.Transport.send_request stdlib.xmlrpc.client.SafeTransport.send_request stdlib.xmlrpc.client.Transport.single_request stdlib.xmlrpc.client.SafeTransport.single_request stdlib.xmlrpc.client.Transport.request stdlib.xmlrpc.client.SafeTransport.request
import xmlrpc.client as rpc


class Calculator:
    def set_debuglevel(self, level):
        print('debug', level)

    def putrequest(self, method, path, skip_accept_encoding=False):
        print(method, path, skip_accept_encoding)
        self.headers = []

    def putheader(self, key, value):
        self.headers.append((key, value))

    def endheaders(self, data):
        print(self.headers)
        params, name = rpc.loads(data)
        if name == 'add':
            reply = (sum(params),)
        else:
            reply = rpc.Fault(11, name)
        self.data = rpc.dumps(reply, methodresponse=True).encode()

    def getresponse(self):
        self.stream = rpc.BytesIO(self.data)
        self.status = 200
        return self

    def getheader(self, key, default):
        return default

    def read(self, n):
        return self.stream.read(n)

    def close(self):
        print('closed')


headers = [('X-Tag', 'two')]
body = rpc.dumps((2, 3, -1), 'add').encode()
unknown = rpc.dumps((), 'unknown').encode()
for transport in (rpc.Transport(headers=headers), rpc.SafeTransport(headers=headers)):
    calculator = Calculator()
    transport.make_connection = lambda host: calculator
    print(transport.send_request('local', '/sum', body, True) is calculator)
    transport.accept_gzip_encoding = False
    transport.user_agent = 'Calculator'
    print(transport.single_request('local', '/sum', body))
    print(transport.request('local', '/sum', body))
    try:
        transport.request('local', '/sum', unknown)
    except rpc.Fault as error:
        print(error.faultCode, error.faultString)
