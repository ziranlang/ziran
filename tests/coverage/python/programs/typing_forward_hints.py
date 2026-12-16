# Covers: stdlib.typing
from __future__ import annotations
from typing import get_type_hints

def identity[T](a: T) -> T:
    return a

class Entry[T]:
    value: T

print(get_type_hints(identity), get_type_hints(Entry))
print(get_type_hints(identity)['return'] is identity.__type_params__[0])
print(get_type_hints(Entry)['value'] is Entry.__type_params__[0])
