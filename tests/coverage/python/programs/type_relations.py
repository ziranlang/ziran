# Covers: builtin.Ellipsis builtin.NotImplemented builtin.type builtin.object
class Base:
    pass
class Derived(Base):
    pass

instance = Derived()
print(Ellipsis is ..., ..., NotImplemented, NotImplemented is not None)
print(type(instance).__name__, type(instance) is Derived, isinstance(instance, Base))
print(issubclass(Derived, (str, Base)), issubclass(Base, Derived), issubclass(Base, object))
print(type(object()) is object, isinstance(False, int), issubclass(bool, int))
for value in [False, 5, 'ZX', None, [1], (1,), b'x', {1}, {'n': 5}, ValueError('bad')]:
    print(type(value).__name__, isinstance(value, object))
try:
    issubclass(1, int)
except TypeError:
    print('invalid class')
