# Covers: stdlib._py_abc
from _py_abc import ABCMeta, get_cache_token

A = ABCMeta('A', (), {})
B = ABCMeta('B', (A,), {'size': lambda self: 7})
print(A.__module__, B.__module__, B().size(), issubclass(B, A))
print(A.register(B) is B, A._abc_negative_cache_version == get_cache_token())
try:
    B.register(A)
except RuntimeError as error:
    print(str(error))
try:
    A.register(1)
except TypeError as error:
    print(str(error))
print(issubclass(int, A), int in A._abc_negative_cache)
print(A.register(int) is int, isinstance(12, A), int in A._abc_cache)
print(A._abc_negative_cache_version == get_cache_token())
