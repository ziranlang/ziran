# Covers: stdlib._collections_abc
import _collections_abc as abc

print(abc.__name__, abc.__all__)
for cls in [abc.Collection, abc.Container, abc.Iterable, abc.Sized, abc.Hashable,
            abc.Mapping, abc.MutableMapping, abc.Sequence, abc.MutableSequence,
            abc.Set, abc.MutableSet, abc.ByteString, abc.Buffer, abc.Reversible,
            abc.Iterator, abc.Generator, abc.Callable]:
    print(cls.__name__, [t.__name__ for t in [int, float, bool, str, bytes, bytearray, tuple, list, set, frozenset, dict, range, memoryview] if issubclass(t, cls)])
print(isinstance(lambda x: x, abc.Callable), isinstance(len, abc.Callable))
print(isinstance(iter([]), abc.Iterator), isinstance((i for i in []), abc.Generator))
