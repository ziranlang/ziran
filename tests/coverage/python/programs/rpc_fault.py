# Covers: stdlib.xmlrpc stdlib.xmlrpc.client.Error stdlib.xmlrpc.client.ResponseError
# Calls: stdlib.xmlrpc.client.Fault
from xmlrpc.client import Fault, Error, loads, dumps, ResponseError

fault=Fault(42, "a&b <failed>")
print(str(fault),repr(fault))
packet=dumps(fault)
print(packet)
try:
    loads(packet)
except Fault as ex:
    print(ex.faultCode, ex.faultString, repr(ex), isinstance(ex,Error))
for payload in ['<other/>','<params><param><value><mystery/></value></param></params>','<params><param><value><boolean>2</boolean></value></param></params>']:
    try:
        print(loads(payload))
    except (ResponseError,TypeError) as ex:
        print(type(ex).__name__, str(ex))
