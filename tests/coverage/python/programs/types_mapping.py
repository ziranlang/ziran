# Covers: stdlib.types
from types import MappingProxyType
from dataclasses import field

items = {'b': 2}
proxy = MappingProxyType(items)
items['a'] = 1
print(proxy, repr(proxy), list(proxy), len(proxy), proxy == items)
print(proxy.get('f', 9), list(proxy.items()), proxy['b'], 'a' in proxy)
print(dict(proxy), proxy.copy(), proxy | {'b': 4}, {'b': 0} | proxy)
meta = field(metadata=items).metadata
print(isinstance(meta, MappingProxyType), meta == proxy)
try:
    proxy['b'] = 9
except TypeError as exc:
    print(str(exc))
try:
    del meta['a']
except TypeError as exc:
    print(str(exc))
print(items)
