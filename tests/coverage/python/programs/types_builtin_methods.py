# Covers: stdlib.types.BuiltinMethodType
from types import BuiltinMethodType

values = []
method = values.append
print(isinstance(method, BuiltinMethodType), isinstance(len, BuiltinMethodType))
print(isinstance(lambda: 0, BuiltinMethodType), isinstance(values, BuiltinMethodType))
method('value')
print(values)
