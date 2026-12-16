# Covers: stdlib._collections_abc
from _collections_abc import MutableSequence, MutableMapping, Set, MappingView

class Vector(MutableSequence):
    def __init__(self):
        self.data = []

    def __len__(self):
        return len(self.data)

    def __getitem__(self, index):
        return self.data[index]

    def __setitem__(self, index, value):
        self.data[index] = value

    def __delitem__(self, index):
        del self.data[index]

    def insert(self, index, value):
        self.data[index:index] = [value]

v = Vector()
v.append(1)
v.extend([2, 3])
v.extend(v)
v.remove(2)
v.reverse()
print(list(v), v.pop(), v.pop(0), list(v))
print(v.clear(), len(v))

class Store(MutableMapping):
    def __init__(self):
        self.data = {}

    def __getitem__(self, k):
        return self.data[k]

    def __setitem__(self, k, v):
        self.data[k] = v

    def __delitem__(self, k):
        del self.data[k]

    def __iter__(self):
        return iter(self.data)

    def __len__(self):
        return len(self.data)

s = Store()
keys, items, values = s.keys(), s.items(), s.values()
print(isinstance(keys, Set), isinstance(items, Set), isinstance(values, MappingView))
s.update({'a': 1, 'b': 2})
s.update([('c', 3), ('b', 4)])
print(s.setdefault('a', 0), s.setdefault('d', 8), s.pop('x', 'missing'))
print(list(keys), list(values), list(items))
print(s.popitem(), s.pop('d'), list(keys))
print(s.clear(), len(items), len(values))
