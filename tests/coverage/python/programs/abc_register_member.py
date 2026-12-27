# Covers: stdlib.abc.ABC stdlib.abc.abstractmethod stdlib.abc.ABCMeta.register
from abc import ABC, ABCMeta, abstractmethod


class Registry(ABC):
    @abstractmethod
    def register(self, name):
        raise NotImplementedError


class Pending(Registry):
    pass


class Ready(Pending):
    def register(self, name):
        return name.upper()


class External:
    pass


for cls in (Registry, Pending, Ready):
    print(sorted(cls.__abstractmethods__))
    try:
        print(cls().register('ready'))
    except TypeError as error:
        print(str(error))
print(ABCMeta.register(Registry, External) is External, issubclass(External, Registry))
print(Ready.register(Ready(), 'direct'))
