# Covers: stdlib._collections_abc
# Calls: stdlib.abc.ABCMeta.register
from _collections_abc import Iterable, Sized, Container, Collection, Sequence, Reversible, Callable

class Bag:
    def __iter__(self):
        return iter([10, 20])

    def __len__(self):
        return 2

    def __contains__(self, item):
        return item in [10, 20]

class Disabled(Bag):
    __iter__ = None

class CallableBag(Bag):
    def __call__(self):
        return 2

    def __reversed__(self):
        return iter([20, 10])

for t in [Iterable, Sized, Container, Collection, Reversible, Callable, Sequence]:
    print(t.__name__, issubclass(Bag, t), isinstance(Disabled(), t), isinstance(CallableBag(), t))
print(Sequence.register(Bag) is Bag, isinstance(Bag(), Sequence))
