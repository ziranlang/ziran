# Covers: stdlib.xmlrpc.client.Decimal.radix
# Calls: stdlib.xmlrpc.client.Binary.decode stdlib.xmlrpc.client.DateTime.decode stdlib.xmlrpc.client.Marshaller.dumps
import xmlrpc.client as rpc

value = rpc.Binary()
print(value.decode(b'YWJjAA=='), list(value.data))
date = rpc.DateTime('20231031T12:00:00')
print(date.decode(' 20240229T01:02:03 '), date.value)
encoder = rpc.Marshaller(allow_none=True)
print(encoder.dumps((value, date, [True, None], {'a': 9})))
print(rpc.Decimal.radix(rpc.Decimal('3.14')))
