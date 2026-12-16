# Covers: stdlib._py_abc
import abc
import _py_abc as pure

print(pure.ABCMeta.__module__, pure.ABCMeta is abc.ABCMeta)
class Container(metaclass=pure.ABCMeta):
    @abc.abstractmethod
    def count(self):
        pass

class Bag(Container):
    def count(self):
        return 4

class Other:
    pass

class Child(Other):
    pass

print(type(Container) is pure.ABCMeta, sorted(Container.__abstractmethods__))
print(isinstance(Bag(), Container), Bag().count())
try:
    Container()
except TypeError as error:
    print(str(error))
old = pure.get_cache_token()
main = abc.get_cache_token()
print(issubclass(Other, Container), issubclass(Child, Container))
print(Container.register(Other) is Other, isinstance(Child(), Container))
print(pure.get_cache_token() > old, abc.get_cache_token() == main)
print(Other in Container._abc_registry, Child in Container._abc_cache)
print(Container._abc_registry_clear(), Container._abc_caches_clear())
print(issubclass(Child, Container))
