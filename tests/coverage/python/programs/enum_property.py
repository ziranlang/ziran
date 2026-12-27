# Covers: stdlib.enum.property stdlib.enum.property.deleter stdlib.enum.property.getter stdlib.enum.property.member stdlib.enum.property.setter
import enum as e


def load(obj):
    return obj._label


def store(obj, value):
    obj._label = value.upper()


def remove(obj):
    del obj._label


prop = e.property()
print(e.property.member, prop.member, prop.fget, prop.fset, prop.fdel)
getter = e.property.getter(prop, load)
setter = e.property.setter(getter, store)
full = e.property.deleter(setter, remove)
print(prop.fget, getter.fset, setter.fdel, full.fget is load, full.fset is store, full.fdel is remove)


class Kind(e.Enum):
    ONE = 1
    label = full


Kind.ONE.label = 'one'
print(Kind.ONE.label)
del Kind.ONE.label
print(hasattr(Kind.ONE, '_label'))
