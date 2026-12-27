# Covers: stdlib.xmlrpc.client.Marshaller.dispatch
# Calls: stdlib.xmlrpc.client.Marshaller.dump_array stdlib.xmlrpc.client.Marshaller.dump_bool stdlib.xmlrpc.client.Marshaller.dump_bytes stdlib.xmlrpc.client.Marshaller.dump_datetime stdlib.xmlrpc.client.Marshaller.dump_double stdlib.xmlrpc.client.Marshaller.dump_instance stdlib.xmlrpc.client.Marshaller.dump_int stdlib.xmlrpc.client.Marshaller.dump_long stdlib.xmlrpc.client.Marshaller.dump_nil stdlib.xmlrpc.client.Marshaller.dump_struct stdlib.xmlrpc.client.Marshaller.dump_unicode
from datetime import datetime
from xmlrpc.client import Binary, DateTime, Marshaller

m = Marshaller(allow_none=True)
parts = []
write = parts.append
m.dump_nil(None, write)
m.dump_bool(True, write)
m.dump_int(-2147483648, write)
m.dump_long(2147483647, write)
m.dump_double(-0.125, write)
m.dump_unicode('<&> ©', write)
m.dump_bytes(bytes(range(61)), write)
m.dump_datetime(datetime(1991, 5, 14, 3, 30, 17), write)
m.dump_array([1, None, {'<': [True]}], write)
m.dump_struct({'abc': ('x', b'\x00')}, write)
m.dump_instance(Binary(b'\xff\\abc'), write)
m.dump_instance(DateTime('20240705T02:13:24'), write)
Marshaller.dispatch[int](m, -11, write)
print(parts)
for value in (2147483648, -2147483649):
    try:
        m.dump_int(value, write)
    except OverflowError as error:
        print(str(error))
print(''.join(parts))
