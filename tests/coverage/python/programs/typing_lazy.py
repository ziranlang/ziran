# Covers: stdlib.typing TypeAlias
from typing import TypeAliasType

seen = []

def resolve():
    seen.append('called')
    return list[Item]

type Deferred = resolve()
print(seen, Deferred.__name__, type(Deferred) is TypeAliasType)
class Item:
    pass

print(Deferred.__value__.__args__[0] is Item, seen)
print(Deferred.__value__ is Deferred.__value__, seen)
