# Covers: stdlib.abc.abstractproperty.fget stdlib.abc.abstractproperty.fset stdlib.abc.abstractproperty.fdel
from abc import ABC, abstractproperty


def read(state):
    return state['value']


def write(state, value):
    state['value'] = value


def drop(state):
    del state['value']


class Abstract(ABC):
    value = abstractproperty(read, write, drop, 'the value')


class Concrete(Abstract):
    value = 12


print(sorted(Abstract.__abstractmethods__), Concrete().value)
prop = Abstract.value
print(type(prop) is abstractproperty, isinstance(prop, property), prop.__isabstractmethod__)
state = {}
put = abstractproperty.fset.__get__(prop)
take = abstractproperty.fget.__get__(prop)
remove = abstractproperty.fdel.__get__(prop)
print(put(state, 35), take(state), remove(state), state)
