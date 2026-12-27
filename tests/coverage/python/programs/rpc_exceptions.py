# Covers: stdlib.xmlrpc.client.Error.add_note stdlib.xmlrpc.client.Error.args stdlib.xmlrpc.client.Error.with_traceback stdlib.xmlrpc.client.Fault.add_note stdlib.xmlrpc.client.Fault.args stdlib.xmlrpc.client.Fault.with_traceback stdlib.xmlrpc.client.ResponseError.add_note stdlib.xmlrpc.client.ResponseError.args stdlib.xmlrpc.client.ResponseError.with_traceback
import xmlrpc.client as rpc

error = rpc.Error('request')
print(type(error).__name__, rpc.Error.args.__get__(error))
print(rpc.Error.add_note(error, 'details'), error.__notes__)
print(rpc.Error.with_traceback(error, None) is error, error.__traceback__)
try:
    raise error
except rpc.Error as exc:
    print(exc is error, exc.__notes__, exc.with_traceback(None) is error)

error = rpc.ResponseError('data')
print(type(error).__name__, rpc.ResponseError.args.__get__(error))
print(rpc.ResponseError.add_note(error, 'details'), error.__notes__)
print(rpc.ResponseError.with_traceback(error, None) is error, error.__traceback__)
try:
    raise error
except rpc.Error as exc:
    print(exc is error, exc.__notes__, exc.with_traceback(None) is error)

error = rpc.Fault(42, 'reason')
print(type(error).__name__, rpc.Fault.args.__get__(error))
print(rpc.Fault.add_note(error, 'details'), error.__notes__)
print(rpc.Fault.with_traceback(error, None) is error, error.__traceback__)
try:
    raise error
except rpc.Error as exc:
    print(exc is error, exc.__notes__, exc.with_traceback(None) is error)
