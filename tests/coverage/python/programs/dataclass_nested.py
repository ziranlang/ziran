# Covers: stdlib.dataclasses
# Calls: stdlib.copy.replace
import dataclasses as dc
import copy

@dc.dataclass
class Item:
    name: str
    tags: list

@dc.dataclass
class Basket:
    items: list
    counts: dict
    region: tuple

item = Item('tea', ['green'])
cart = Basket([item], {'tea': 2}, (3, 4))
result = dc.asdict(cart)
result['items'][0]['tags'].append('sale')
print(cart, result)
print(dc.astuple(cart), dc.asdict(cart, dict_factory=list), dc.astuple(item, tuple_factory=list))
print(copy.replace(item, name='coffee'), dc.replace(item, name='cake').tags is item.tags)
item.tags.append(item)
print(item)
