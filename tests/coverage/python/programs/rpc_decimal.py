# Covers: stdlib.xmlrpc.client.Decimal stdlib.xmlrpc.client.Decimal.adjusted stdlib.xmlrpc.client.Decimal.as_integer_ratio stdlib.xmlrpc.client.Decimal.as_tuple stdlib.xmlrpc.client.Decimal.canonical stdlib.xmlrpc.client.Decimal.conjugate stdlib.xmlrpc.client.Decimal.copy_abs stdlib.xmlrpc.client.Decimal.copy_negate stdlib.xmlrpc.client.Decimal.copy_sign stdlib.xmlrpc.client.Decimal.fma stdlib.xmlrpc.client.Decimal.from_float stdlib.xmlrpc.client.Decimal.imag stdlib.xmlrpc.client.Decimal.is_canonical stdlib.xmlrpc.client.Decimal.is_finite stdlib.xmlrpc.client.Decimal.is_infinite stdlib.xmlrpc.client.Decimal.is_nan stdlib.xmlrpc.client.Decimal.is_normal stdlib.xmlrpc.client.Decimal.is_qnan stdlib.xmlrpc.client.Decimal.is_signed stdlib.xmlrpc.client.Decimal.is_snan stdlib.xmlrpc.client.Decimal.is_subnormal stdlib.xmlrpc.client.Decimal.is_zero stdlib.xmlrpc.client.Decimal.normalize stdlib.xmlrpc.client.Decimal.number_class stdlib.xmlrpc.client.Decimal.quantize stdlib.xmlrpc.client.Decimal.real stdlib.xmlrpc.client.Decimal.same_quantum stdlib.xmlrpc.client.Decimal.scaleb stdlib.xmlrpc.client.Decimal.to_eng_string stdlib.xmlrpc.client.Decimal.to_integral stdlib.xmlrpc.client.Decimal.to_integral_exact stdlib.xmlrpc.client.Decimal.to_integral_value
import xmlrpc.client as rpc
from decimal import Decimal

print(rpc.Decimal is Decimal, rpc.Decimal.from_float(0.125))
x = rpc.Decimal('-23.1250')
print(rpc.Decimal.as_tuple(x), rpc.Decimal.as_integer_ratio(x), rpc.Decimal.adjusted(x))
print(rpc.Decimal.copy_abs(x), rpc.Decimal.copy_sign(x, 1), rpc.Decimal.copy_negate(x))
print(rpc.Decimal.is_canonical(x), rpc.Decimal.canonical(x) is x, rpc.Decimal.conjugate(x) is x)
print(rpc.Decimal.real.__get__(x) is x, rpc.Decimal.imag.__get__(x))
print(rpc.Decimal.to_integral(x), rpc.Decimal.to_integral_value(x), rpc.Decimal.to_integral_exact(x))
print(rpc.Decimal.quantize(x, Decimal('0.01')), rpc.Decimal.normalize(x), rpc.Decimal.scaleb(x, 2))
print(rpc.Decimal.same_quantum(x, Decimal('1.0000')), rpc.Decimal.fma(x, -2, 5))
for item in (x, Decimal('-0'), Decimal('Infinity'), Decimal('NaN'), Decimal('sNaN')):
    print(rpc.Decimal.is_finite(item), rpc.Decimal.is_signed(item), rpc.Decimal.is_zero(item),
          rpc.Decimal.is_normal(item), rpc.Decimal.is_subnormal(item), rpc.Decimal.is_infinite(item))
    print(rpc.Decimal.is_nan(item), rpc.Decimal.is_snan(item), rpc.Decimal.is_qnan(item),
          rpc.Decimal.number_class(item), rpc.Decimal.to_eng_string(item))
