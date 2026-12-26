# Covers: stdlib.collections.abc.ItemsView.isdisjoint stdlib.collections.abc.KeysView.isdisjoint stdlib.collections.abc.Mapping.get stdlib.collections.abc.Mapping.items stdlib.collections.abc.Mapping.keys stdlib.collections.abc.Mapping.values stdlib.collections.abc.MutableMapping.clear stdlib.collections.abc.MutableMapping.get stdlib.collections.abc.MutableMapping.items stdlib.collections.abc.MutableMapping.keys stdlib.collections.abc.MutableMapping.pop stdlib.collections.abc.MutableMapping.popitem stdlib.collections.abc.MutableMapping.setdefault stdlib.collections.abc.MutableMapping.update stdlib.collections.abc.MutableMapping.values
from collections import abc, UserDict

store = UserDict({'a': 1, 'b': 2})
keys = abc.Mapping.keys(store)
values = abc.Mapping.values(store)
items = abc.Mapping.items(store)
print(abc.Mapping.get(store, 'a'), abc.MutableMapping.get(store, 'missing', 3))
print(list(abc.MutableMapping.keys(store)), list(abc.MutableMapping.values(store)))
print(list(abc.MutableMapping.items(store)))
print(abc.MutableMapping.setdefault(store, 'c', 4))
abc.MutableMapping.update(store, [('a', 7), ('d', 9)])
print(list(keys), list(values), list(items))
print(abc.KeysView.isdisjoint(keys, ('a', 'x')), abc.ItemsView.isdisjoint(items, [('b', 3)]))
print(abc.MutableMapping.pop(store, 'c'), abc.MutableMapping.popitem(store))
abc.MutableMapping.clear(store)
print(list(keys), list(values), list(items))
