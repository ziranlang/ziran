# Covers: stdlib._weakref stdlib._weakrefset stdlib.weakref
import _weakref
import _weakrefset
import weakref


class Item:
    def __init__(self, key):
        self.key = key

    def __eq__(self, other):
        return isinstance(other, Item) and self.key == other.key

    def __hash__(self):
        return self.key


def keys(items):
    return sorted(item.key for item in items)


a, b, c, d = [Item(n) for n in range(1, 5)]
equal = Item(1)
print(weakref.ref is _weakref.ref, weakref.ReferenceType is _weakref.ReferenceType)
print(weakref.WeakSet is _weakrefset.WeakSet)
print(weakref.ref.__name__, weakref.ReferenceType.__module__, weakref.WeakSet.__module__)
print(weakref.WeakSet[Item].__origin__ is weakref.WeakSet, weakref.WeakSet[Item].__args__ == (Item,))
try:
    weakref.ref(a, callback=print)
except TypeError as error:
    print(str(error))
callback = print
one = _weakref.ref(a, callback)
two = weakref.ref(equal)
print(one() is a, one.__callback__ is callback, two.__callback__, hash(one) == hash(a))
print(one == two, one != weakref.ref(b), one == a, len({one, two}))
left = _weakrefset.WeakSet([a, b, equal])
right = weakref.WeakSet([b, c])
print(keys(left), len(left), a in left, equal in left, 1 in left)
print(keys(left | right), keys(left & right), keys(left ^ right), keys(left - right))
print(left == left.copy(), left == {a, b}, left < (left | right), left.isdisjoint([c]))
left |= right
left &= [a, c, d]
print(keys(left))
left ^= [b, d]
left -= [a, c]
print(keys(left))
left.remove(b)
left.discard(c)
print(left.pop() is d, len(left))
print(left == right, left.issubset(right), right.issuperset([]), right > left)
right.update([d])
print(keys(right.difference([c])), keys(right.intersection([b])), keys(right.union([a])))
right.symmetric_difference_update([b, d, d])
print(keys(right))
right.difference_update(right)
try:
    right.pop()
except KeyError as error:
    print(error.args)
for method in (right.add, right.remove, right.discard):
    try:
        method(1)
    except TypeError as error:
        print(str(error))


class Unhashable:
    __hash__ = None


value = Unhashable()
reference = weakref.ref(value)
for operation in (lambda: hash(reference), lambda: right.add(value), lambda: value in right):
    try:
        operation()
    except TypeError as error:
        print(str(error))
