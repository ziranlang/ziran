# Covers: stdlib._collections_abc
from _collections_abc import KeysView, ItemsView, ValuesView, Collection, Set, MappingView, Reversible

data = {'red': 1, 'blue': 2}
keys = data.keys()
items = data.items()
values = data.values()
for view in [keys, items, values]:
    print(type(view).__name__, isinstance(view, MappingView), isinstance(view, Collection), isinstance(view, Set))
    print(isinstance(view, KeysView), isinstance(view, ItemsView), isinstance(view, ValuesView), isinstance(view, Reversible))
    print(list(view), len(view))
print('blue' in keys, 1 in values, ('red', 1) in items, ('red', 3) in items)
data['red'] = 4
del data['blue']
data['green'] = 3
print(list(items), list(keys), list(values))
print(list(reversed(items)), list(reversed(keys)), list(reversed(values)))
