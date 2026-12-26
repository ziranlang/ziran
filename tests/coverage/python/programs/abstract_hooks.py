# Covers: stdlib.abc
# Calls: stdlib.abc.ABCMeta
from abc import ABC, ABCMeta, abstractmethod

class Named(ABC):
    @classmethod
    def __subclasshook__(cls, candidate):
        if cls is Named and hasattr(candidate, 'name'):
            return True
        return NotImplemented

class Box:
    name = 'box'
    length = 3

print(issubclass(Box, Named), isinstance(Box(), Named), issubclass(str, Named))
Dynamic = ABCMeta('Dynamic', (Named,), {'show': lambda self: self.name, 'name': 'ZX'})
print(Dynamic.__name__, issubclass(Dynamic, Named), Dynamic().show())
print(Box.name, Box.length, getattr(str, 'name', None), hasattr(str, 'length'))
