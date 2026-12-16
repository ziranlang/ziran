# Covers: stdlib.abc
from abc import ABC, ABCMeta, abstractmethod, update_abstractmethods

class Reader(ABC):
    @abstractmethod
    def read(self):
        return 5

    @property
    @abstractmethod
    def size(self):
        pass

    @classmethod
    @abstractmethod
    def label(cls):
        pass

class Partial(Reader):
    def read(self):
        return super().read() + 1

    @classmethod
    def label(cls):
        return cls.__name__

class File(Partial):
    @property
    def size(self):
        return self.read() * 2

for cls in (Reader, Partial, File):
    print(type(cls) is ABCMeta, sorted(cls.__abstractmethods__))
    try:
        obj = cls()
        print(obj.read(), obj.size, cls.label())
    except TypeError as exc:
        print(str(exc))
Partial.size = 12
print(update_abstractmethods(Partial) is Partial, Partial().size)
