# Covers: stdlib.xmlrpc.client.Transport stdlib.xmlrpc.client.SafeTransport
# Calls: stdlib.xmlrpc.client.Transport.make_connection stdlib.xmlrpc.client.SafeTransport.make_connection stdlib.xmlrpc.client.Transport.close stdlib.xmlrpc.client.SafeTransport.close
from xmlrpc.client import Transport, SafeTransport

for transport in (Transport(), SafeTransport()):
    for endpoint in ('localhost', 'one%20two@localhost:8001', '[::1]:8443'):
        link = transport.make_connection(endpoint)
        print(type(link).__name__, link.host, link.port, transport._extra_headers)
        print(link is transport.make_connection(host=endpoint))
        print(transport.close(), transport._connection)
        print(link is transport.make_connection(endpoint))
        transport.close()
