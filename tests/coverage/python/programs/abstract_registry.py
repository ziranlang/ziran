# Covers: stdlib.abc
import abc
from abc import *

class Root(metaclass=ABCMeta):
    pass

class Branch(Root):
    pass

start = get_cache_token()
@Branch.register
class Leaf:
    pass

class Child(Leaf):
    pass

print(abc.__name__, hasattr(abc, '__all__'), type(Root) is ABCMeta)
print(get_cache_token() != start, issubclass(Leaf, Root), isinstance(Child(), Branch))
start = get_cache_token()
print(Branch.register(Leaf) is Leaf, Root.register(Child) is Child, get_cache_token() == start)
print(issubclass(Branch, Leaf), issubclass(Child, (str, Root)))
for candidate in (Root, object, 1):
    try:
        Branch.register(candidate)
    except (RuntimeError, TypeError) as exc:
        print(type(exc).__name__, str(exc))
