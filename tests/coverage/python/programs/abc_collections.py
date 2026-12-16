# Covers: stdlib._collections_abc stdlib.collections
import _collections_abc as internal
import collections.abc
from collections import abc
from collections.abc import Sequence, Mapping, MutableMapping, Collection, MutableSequence
from collections import Counter, deque

print(abc.__name__, internal is abc, abc is collections.abc)
print(abc.Sequence is Sequence, Sequence.__module__, Sequence.__name__)
print(issubclass(MutableMapping, Mapping), issubclass(Sequence, Collection))
print(issubclass(abc.Set, Collection), issubclass(Mapping, abc.Iterable))
print(isinstance(Counter('abc'), Mapping), isinstance(deque([1, 2]), MutableSequence))
print(isinstance({}, abc.Container), isinstance([], Sequence), isinstance((), abc.MutableSequence))
