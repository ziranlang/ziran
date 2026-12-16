# Covers: stdlib.typing ClassDef FunctionDef
from typing import get_origin, get_args

class Pair[K, V]:
    key: K
    value: V

    def __init__(self, key: K, value: V):
        self.key = key
        self.value = value

    def read(self) -> V:
        return self.value

def first[T](items: list[T]) -> T:
    return items[0]

p = Pair[str, int]('size', 9)
print(p.key, p.read(), Pair.__type_params__, Pair.__annotations__)
print(Pair.read.__annotations__['return'] is Pair.__type_params__[1])
print(first.__type_params__, first.__annotations__, first([7, 8]))
print(get_origin(p.__orig_class__) is Pair, get_args(p.__orig_class__))
