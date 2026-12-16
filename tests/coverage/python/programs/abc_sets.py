# Covers: stdlib._collections_abc
from _collections_abc import MutableSet

class Unique(MutableSet):
    def __init__(self, values):
        self.data = {k: None for k in values}

    def __contains__(self, value):
        return value in self.data

    def __len__(self):
        return len(self.data)

    def __iter__(self):
        return iter(self.data)

    def add(self, value):
        self.data[value] = None

    def discard(self, value):
        if value in self.data:
            del self.data[value]

a = Unique('abca')
b = Unique('ab')
print(a > b, a >= b, b < a, b <= a, a == b, a == Unique('bca'))
print(a.isdisjoint('pq'), b.isdisjoint('ba'))
print(a.pop(), list(a))
a.remove('c')
try:
    a.remove('c')
except KeyError as error:
    print(type(error).__name__)
print(list(a), a.clear(), len(a))
