# Covers: stdlib.abc.ABCMeta.mro stdlib.abc.ABC
from abc import ABCMeta, ABC


class Top(ABC):
    pass


class Left(Top):
    pass


class Right(Top):
    pass


class Join(Left, Right):
    pass


for cls in (Top, Left, Right, Join):
    order = ABCMeta.mro(cls)
    print([base.__name__ for base in order])
    order.pop()
    print(tuple(ABCMeta.mro(cls)) == cls.__mro__)
