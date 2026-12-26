# Covers: stdlib._abc stdlib.abc
# Calls: stdlib.abc.get_cache_token
import _abc
import abc

calls = []

class Tag(abc.ABC):
    @classmethod
    def __subclasshook__(cls, item):
        calls.append(item.__name__)
        return NotImplemented

class Item:
    pass

print(_abc.get_cache_token is abc.get_cache_token)
print(_abc._abc_subclasscheck(Tag, Item), isinstance(Item(), Tag), calls)
old = _abc.get_cache_token()
print(_abc._abc_register(Tag, Item) is Item, old != abc.get_cache_token())
print(_abc._abc_instancecheck(Tag, Item()), issubclass(Item, Tag), calls)
print(_abc._reset_registry(Tag), _abc._reset_caches(Tag))
print(isinstance(Item(), Tag), calls)
