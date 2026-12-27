# Covers: stdlib.xmlrpc.client.APPLICATION_ERROR stdlib.xmlrpc.client.FastMarshaller stdlib.xmlrpc.client.FastParser stdlib.xmlrpc.client.FastUnmarshaller stdlib.xmlrpc.client.INTERNAL_ERROR stdlib.xmlrpc.client.INVALID_ENCODING_CHAR stdlib.xmlrpc.client.INVALID_METHOD_PARAMS stdlib.xmlrpc.client.INVALID_XMLRPC stdlib.xmlrpc.client.METHOD_NOT_FOUND stdlib.xmlrpc.client.NOT_WELLFORMED_ERROR stdlib.xmlrpc.client.PARSE_ERROR stdlib.xmlrpc.client.ProtocolError stdlib.xmlrpc.client.ProtocolError.add_note stdlib.xmlrpc.client.ProtocolError.args stdlib.xmlrpc.client.ProtocolError.with_traceback stdlib.xmlrpc.client.SERVER_ERROR stdlib.xmlrpc.client.SYSTEM_ERROR stdlib.xmlrpc.client.TRANSPORT_ERROR stdlib.xmlrpc.client.UNSUPPORTED_ENCODING stdlib.xmlrpc.client.WRAPPERS
import xmlrpc.client as rpc
from xmlrpc.client import ProtocolError

print(rpc.PARSE_ERROR, rpc.SERVER_ERROR, rpc.APPLICATION_ERROR, rpc.SYSTEM_ERROR, rpc.TRANSPORT_ERROR)
print(rpc.NOT_WELLFORMED_ERROR, rpc.UNSUPPORTED_ENCODING, rpc.INVALID_ENCODING_CHAR)
print(rpc.INVALID_XMLRPC, rpc.METHOD_NOT_FOUND, rpc.INVALID_METHOD_PARAMS, rpc.INTERNAL_ERROR)
print(rpc.FastMarshaller is None, rpc.FastParser is None, rpc.FastUnmarshaller is None)
for item in (rpc.Binary(b'data'), rpc.DateTime('20241201T12:00:00'), 'text'):
    print(isinstance(item, rpc.WRAPPERS))
headers = {'Retry-After': '30'}
error = rpc.ProtocolError('localhost/rpc', 503, 'Busy', headers)
print(ProtocolError is rpc.ProtocolError, isinstance(error, rpc.Error))
print(rpc.ProtocolError.args.__get__(error), str(error), repr(error))
print(error.url, error.errcode, error.errmsg, error.headers is headers)
error.errcode = 429
try:
    raise error
except ProtocolError as exc:
    print(rpc.ProtocolError.add_note(exc, 'request'), exc.__notes__, str(exc))
    print(rpc.ProtocolError.with_traceback(exc, None) is exc)
