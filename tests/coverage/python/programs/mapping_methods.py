# Covers: stdlib.collections.ChainMap.fromkeys stdlib.collections.Counter.fromkeys stdlib.collections.OrderedDict.fromkeys stdlib.collections.UserDict.fromkeys stdlib.collections.defaultdict.fromkeys
# Calls: stdlib.collections.ChainMap.clear stdlib.collections.ChainMap.copy stdlib.collections.ChainMap.items stdlib.collections.ChainMap.keys stdlib.collections.ChainMap.popitem stdlib.collections.ChainMap.setdefault stdlib.collections.ChainMap.update stdlib.collections.ChainMap.values stdlib.collections.Counter.clear stdlib.collections.Counter.get stdlib.collections.Counter.keys stdlib.collections.Counter.pop stdlib.collections.Counter.popitem stdlib.collections.Counter.setdefault stdlib.collections.Counter.values stdlib.collections.OrderedDict.clear stdlib.collections.OrderedDict.copy stdlib.collections.OrderedDict.get stdlib.collections.OrderedDict.keys stdlib.collections.OrderedDict.pop stdlib.collections.OrderedDict.setdefault stdlib.collections.OrderedDict.update stdlib.collections.OrderedDict.values stdlib.collections.UserDict stdlib.collections.UserDict.clear stdlib.collections.UserDict.copy stdlib.collections.UserDict.get stdlib.collections.UserDict.items stdlib.collections.UserDict.keys stdlib.collections.UserDict.pop stdlib.collections.UserDict.popitem stdlib.collections.UserDict.setdefault stdlib.collections.UserDict.update stdlib.collections.UserDict.values stdlib.collections.defaultdict.clear stdlib.collections.defaultdict.copy stdlib.collections.defaultdict.keys stdlib.collections.defaultdict.pop stdlib.collections.defaultdict.popitem stdlib.collections.defaultdict.setdefault stdlib.collections.defaultdict.update stdlib.collections.defaultdict.values
"""Exercise mapping factories, live views, copies and removal order."""
import collections as c


def check(data):
    keys, values, items = data.keys(), data.values(), data.items()
    print(list(items), data.get('missing', 7))
    print(data.setdefault('c', 3), data.setdefault('b', 8))
    data.update({'a': 4, 'd': 5})
    print(list(keys), list(values), list(items))
    saved = data.copy()
    print(data.pop('b'), data.popitem())
    print(list(items), list(saved.items()))
    data.clear()
    print(list(keys), list(values), list(items), list(saved.items()))


check(c.UserDict.fromkeys('aba', 1))
check(c.OrderedDict.fromkeys('aba', 1))
check(c.defaultdict.fromkeys('aba', 1))
check(c.ChainMap.fromkeys('aba', 1))
try:
    c.Counter.fromkeys('aba')
except NotImplementedError as error:
    print(str(error))
check(c.Counter('ab'))
base = c.UserDict({'key': 20})
child = c.ChainMap({'key': 1}, base)
view = child.parents
base['key'] = 30
print(view['key'], child['key'])
child.clear()
print(child['key'])
counts = c.defaultdict(list)
print(counts.default_factory is list, counts.default_factory())
