# Covers: stdlib.abc stdlib.abc.ABC stdlib.abc.abstractclassmethod stdlib.abc.abstractproperty stdlib.abc.abstractstaticmethod
from abc import ABC, abstractclassmethod, abstractstaticmethod, abstractproperty

class Base(ABC):
    @abstractclassmethod
    def build(cls):
        return cls.__name__

    @abstractstaticmethod
    def identity(x):
        return x

    @abstractproperty
    def key(self):
        return 'id'

print(sorted(Base.__abstractmethods__), Base.build(), Base.identity(42))

class Item(Base):
    @classmethod
    def build(cls):
        return cls()

    @staticmethod
    def identity(x):
        return x + 1

    key = 3

print(Item.build().key, Item.identity(5))
