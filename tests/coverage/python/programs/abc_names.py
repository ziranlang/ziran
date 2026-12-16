# Covers: stdlib.collections stdlib._collections_abc
import collections as pkg
from collections import Counter, abc as external
import collections.abc as direct
from collections.abc import *
from _collections_abc import Sequence as Internal
import collections

print(pkg is collections, pkg.abc is direct, direct is external)
print(pkg.__name__, pkg.__all__, direct.__name__)
print(Internal is Sequence, issubclass(Sequence, Reversible), issubclass(Mapping, Collection))
print(issubclass(Counter, MutableMapping), issubclass(pkg.deque, MutableSequence))
print(issubclass(pkg.UserString, Sequence), issubclass(pkg.UserDict, Mapping))
print(type(Counter('xx')) is pkg.Counter, type(pkg.deque()) is pkg.deque)
print(Sequence[int], Mapping[str, list[int]], Sequence[int].__origin__ is Sequence)
for cls in [Collection, Mapping, MutableMapping, Set, MutableSet, Sequence]:
    print(cls.__name__, sorted(cls.__abstractmethods__))
    try:
        cls()
    except TypeError as error:
        print(str(error))
