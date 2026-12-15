# Covers: stdlib.copy
import copy
from copy import deepcopy as clone

shared = [1]
values = {'a': shared, 'b': shared}
shallow = copy.copy(values)
deep = clone(values)
shared.append(2)
print(shallow is not values, shallow['a'] is shared, deep['a'] is deep['b'], deep['a'] is shared)
print(shallow['a'], deep['b'])
loop = []
loop.append(loop)
duplicate = clone(loop)
print(duplicate is not loop, duplicate[0] is duplicate)
record = (shared, 4)
other = clone(record)
fixed = (1, 'word')
print(copy.copy(record) is record, other[0] is not shared, clone(fixed) is fixed, type(other) is tuple)


class Box:
    def __init__(self, items):
        self.items = items

    def add(self, value):
        self.items.append(value)

    def __replace__(self, *, items):
        return Box(items)


box = Box(shared)
box.parent = box
new = clone(box)
new.add(3)
print(new.parent is new, new.items, box.items, copy.copy(box).items is box.items)
print(copy.replace(box, items=[8]).items)


class Hook:
    def __copy__(self):
        return 'shallow'

    def __deepcopy__(self, memo):
        return 'deep'


hook = Hook()
print(copy.copy(hook), clone(hook))
print(clone(values, {id(shared): [9]})['b'])
try:
    copy.replace(shared, bad=2)
except TypeError:
    print('not replaceable')


class Stateful:
    def __getstate__(self):
        return {'items': self.items}

    def __setstate__(self, state):
        self.restored = state['items']


state = Stateful()
state.items = shared
memo = {}
restored = clone(state, memo=memo)
print(restored.restored, restored.restored is shared, memo[id(state)] is restored)
print(clone(state, memo) is restored)
