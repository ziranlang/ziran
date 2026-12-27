# Covers: stdlib.abc.abstractproperty
# Calls: stdlib.abc.abstractproperty.getter stdlib.abc.abstractproperty.setter stdlib.abc.abstractproperty.deleter
from abc import abstractproperty


def read(state):
    return state[0]


def write(state, value):
    state[0] = value


def drop(state):
    del state[0]


prop = abstractproperty()
prop = prop.getter(read)
prop = prop.setter(write)
prop = prop.deleter(drop)
state = [11, 12]
print(prop.__isabstractmethod__, prop.fget(state))
print(prop.fset(state, 51), prop.fget(state))
print(prop.fdel(state), state)
