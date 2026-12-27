# Covers: stdlib.xmlrpc.client.Boolean.as_integer_ratio stdlib.xmlrpc.client.Boolean.bit_count stdlib.xmlrpc.client.Boolean.bit_length stdlib.xmlrpc.client.Boolean.conjugate stdlib.xmlrpc.client.Boolean.denominator stdlib.xmlrpc.client.Boolean.from_bytes stdlib.xmlrpc.client.Boolean.imag stdlib.xmlrpc.client.Boolean.is_integer stdlib.xmlrpc.client.Boolean.numerator stdlib.xmlrpc.client.Boolean.real stdlib.xmlrpc.client.Boolean.to_bytes stdlib.xmlrpc.client.boolean.as_integer_ratio stdlib.xmlrpc.client.boolean.bit_count stdlib.xmlrpc.client.boolean.bit_length stdlib.xmlrpc.client.boolean.conjugate stdlib.xmlrpc.client.boolean.denominator stdlib.xmlrpc.client.boolean.from_bytes stdlib.xmlrpc.client.boolean.imag stdlib.xmlrpc.client.boolean.is_integer stdlib.xmlrpc.client.boolean.numerator stdlib.xmlrpc.client.boolean.real stdlib.xmlrpc.client.boolean.to_bytes
import xmlrpc.client as rpc

print(rpc.Boolean is bool, rpc.boolean is bool)
for value in (True, False):
    print(rpc.Boolean.bit_count(value), rpc.Boolean.bit_length(value), rpc.Boolean.is_integer(value))
    print(rpc.Boolean.as_integer_ratio(value), rpc.Boolean.conjugate(value))
    print(rpc.Boolean.numerator.__get__(value), rpc.Boolean.denominator.__get__(value),
          rpc.Boolean.real.__get__(value), rpc.Boolean.imag.__get__(value))
    print(rpc.Boolean.from_bytes(rpc.Boolean.to_bytes(value, 3, 'big')) is value)
    print(rpc.boolean.bit_count(value), rpc.boolean.bit_length(value), rpc.boolean.is_integer(value))
    print(rpc.boolean.as_integer_ratio(value), rpc.boolean.conjugate(value))
    print(rpc.boolean.numerator.__get__(value), rpc.boolean.denominator.__get__(value),
          rpc.boolean.real.__get__(value), rpc.boolean.imag.__get__(value))
    print(rpc.boolean.from_bytes(rpc.boolean.to_bytes(value, 2, 'little'), 'little') is value)
print(rpc.Boolean.from_bytes(b'\x07') is True, rpc.boolean.from_bytes(b'\0') is False)
