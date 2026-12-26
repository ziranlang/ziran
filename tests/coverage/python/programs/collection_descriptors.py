# Covers: stdlib.collections.deque.maxlen stdlib.collections.defaultdict.default_factory stdlib.collections.ChainMap.parents
from collections import ChainMap, defaultdict, deque

queue = deque([1, 2, 3], maxlen=2)
print(deque.maxlen.__get__(queue), queue.maxlen, list(queue))
print(deque.maxlen.__get__(None, deque) is deque.maxlen)
counts = defaultdict(list)
print(defaultdict.default_factory.__get__(counts) is list, counts['a'])
print(defaultdict.default_factory.__set__(counts, int), counts['b'])
print(defaultdict.default_factory.__delete__(counts), counts.default_factory)
try:
    print(counts['c'])
except KeyError as error:
    print(str(error))
base = {'x': 1}
child = ChainMap({'x': 3}, base)
parents = ChainMap.parents.__get__(child)
base['x'] = 7
print(child['x'], parents['x'], child.parents['x'])
for field in (deque.maxlen, defaultdict.default_factory):
    try:
        field.__get__(0)
    except TypeError as error:
        print(str(error))
try:
    deque.maxlen.__set__(queue, 5)
except AttributeError as error:
    print(str(error))
try:
    deque.maxlen.__delete__(queue)
except AttributeError as error:
    print(str(error))


class Defaults(defaultdict):
    pass


other = Defaults(list)
print(defaultdict.default_factory.__get__(other) is list)
other.default_factory = int
print(defaultdict.default_factory.__get__(other) is int, other['x'])
del other.default_factory
print(other.default_factory)
