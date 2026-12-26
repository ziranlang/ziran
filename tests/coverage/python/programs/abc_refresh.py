# Covers: stdlib.abc
# Calls: stdlib.abc.update_abstractmethods
from abc import ABC, abstractmethod, update_abstractmethods

class Operation(ABC):
    @abstractmethod
    def apply(self, value):
        pass

class AddOne(Operation):
    pass

AddOne.apply = lambda self, value: value + 1
try:
    AddOne()
except TypeError as exc:
    print(str(exc))
print(update_abstractmethods(AddOne) is AddOne, AddOne().apply(5))

class Derived(AddOne):
    pass

print(sorted(Derived.__abstractmethods__), Derived().apply(9))
