# Covers: stdlib.typing stdlib.dataclasses
from dataclasses import dataclass, fields, replace
from typing import get_args, get_origin

@dataclass
class Entry[K, V = str]:
    key: K
    value: V

pair = Entry[int](3, 'tea')
print(pair, replace(pair, key=4), get_origin(pair.__orig_class__) is Entry)
print(get_args(pair.__orig_class__), [f.type for f in fields(pair)])
print(Entry.__type_params__[1].has_default(), Entry.__type_params__[1].__default__)
