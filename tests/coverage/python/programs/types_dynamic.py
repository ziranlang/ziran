# Covers: stdlib.types.DynamicClassAttribute
# Calls: stdlib.types.DynamicClassAttribute.getter stdlib.types.DynamicClassAttribute.setter stdlib.types.DynamicClassAttribute.deleter
from types import DynamicClassAttribute


def read(obj):
    """Read the underlying number."""
    return obj.number


def twice(obj):
    """Double the underlying number."""
    return obj.number * 2


def write(obj, value):
    obj.number = value


def remove(obj):
    del obj.number


first = DynamicClassAttribute(read)
second = first.getter(twice)
third = second.setter(write)
last = third.deleter(remove)
fixed = DynamicClassAttribute(read, doc='fixed').getter(twice)
for desc in (first, second, third, last, fixed):
    print(desc.__doc__, desc.fget is read, desc.fset is write, desc.fdel is remove)
    print(desc.__isabstractmethod__, desc.overwrite_doc, isinstance(desc, DynamicClassAttribute))


class Counter:
    value = last
    default = first

    def __init__(self):
        self.number = 4


counter = Counter()
print(counter.value, counter.default)
counter.value = 11
print(counter.value, counter.default)
for action in (lambda: Counter.value, lambda: setattr(counter, 'default', 5),
               lambda: delattr(counter, 'default'), lambda: DynamicClassAttribute().__get__(counter)):
    try:
        action()
    except AttributeError as error:
        print(type(error).__name__, repr(str(error)))
del counter.value
print(hasattr(counter, 'number'))
read.__isabstractmethod__ = True
abstract = DynamicClassAttribute(read)
print(abstract.__isabstractmethod__, abstract.__get__(None, Counter) is abstract)


class Special(DynamicClassAttribute):
    pass


class Derived(Counter):
    scaled = Special(twice).setter(write).deleter(remove)


other = Derived()
print(type(Derived.__dict__['scaled']) is Special, other.scaled)
other.scaled = 13
print(other.scaled, other.value)
del other.value
print(hasattr(other, 'number'))
