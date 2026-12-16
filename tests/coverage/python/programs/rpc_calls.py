# Covers: stdlib.xmlrpc
import xmlrpc.client
from xmlrpc import client as rpc
from xmlrpc.client import dumps, loads

print(xmlrpc.client is rpc, dumps is rpc.dumps)
args = ('<greeting>& π', -17, True, 1.25, [False, None], {'name&': ('a', 2)})
for method in ['example.test', None]:
    text = dumps(args, methodname=method, allow_none=True)
    print(text)
    print(loads(text))
print(dumps((), 'empty'))
print(dumps(({'result': [1, 2]},), methodresponse=True, encoding='iso-8859-1'))
