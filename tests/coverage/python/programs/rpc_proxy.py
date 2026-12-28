# Covers: stdlib.xmlrpc.client.ServerProxy stdlib.xmlrpc.client.Server
import xmlrpc.client as rpc


class LocalSum:
    def request(self, host, handler, data, *, verbose):
        args, method = rpc.loads(data)
        print(host, handler, verbose, method, args)
        if method == 'pair':
            return args
        result = sum(value for value in args if value is not None)
        return rpc.loads(rpc.dumps((result,), methodresponse=True))[0]

    def close(self):
        print('closed')


print(rpc.Server is rpc.ServerProxy)
for url in ('http://localhost:8080', 'https://localhost/path?q=7#section'):
    with rpc.Server(url) as standard:
        print(repr(standard), type(standard('transport')).__name__)
    transport = LocalSum()
    with rpc.ServerProxy(url, transport=transport, verbose=True, allow_none=True) as server:
        print(repr(server), server('transport') is transport)
        add = server.math.add
        print(add(2, 4), add(3, None, 5), server.pair(1, 9))
        print(getattr(server, 'sum-list')(3, -8))
        try:
            server('missing')
        except AttributeError as exc:
            print(str(exc))
    server('close')()
try:
    rpc.ServerProxy('ftp://localhost')
except OSError as exc:
    print(str(exc))
