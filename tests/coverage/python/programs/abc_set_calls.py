# Covers: stdlib.collections.abc.MutableSet.add stdlib.collections.abc.MutableSet.clear stdlib.collections.abc.MutableSet.discard stdlib.collections.abc.MutableSet.isdisjoint stdlib.collections.abc.MutableSet.pop stdlib.collections.abc.MutableSet.remove stdlib.collections.abc.Set.isdisjoint
from collections import abc


class Bag(abc.MutableSet):
    def __init__(self, values):
        self.values = dict.fromkeys(values)

    def __iter__(self):
        return iter(self.values)

    def __len__(self):
        return len(self.values)

    def __contains__(self, value):
        return value in self.values

    def add(self, value):
        self.values[value] = None

    def discard(self, value):
        self.values.pop(value, None)


bag = Bag('axby')
print(abc.Set.isdisjoint(bag, 'cd'), abc.MutableSet.isdisjoint(bag, 'x'))
abc.MutableSet.remove(bag, 'x')
print(abc.MutableSet.pop(bag), list(bag))
for method in (abc.MutableSet.add, abc.MutableSet.discard):
    try:
        method(bag, 'x')
    except NotImplementedError as error:
        print(error.args)
abc.MutableSet.clear(bag)
print(len(bag))
