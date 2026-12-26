# Covers: stdlib.collections.abc.AsyncGenerator stdlib.collections.abc.AsyncIterable stdlib.collections.abc.AsyncIterator stdlib.collections.abc.Awaitable stdlib.collections.abc.Buffer stdlib.collections.abc.ByteString stdlib.collections.abc.Callable stdlib.collections.abc.Collection stdlib.collections.abc.Container stdlib.collections.abc.Coroutine stdlib.collections.abc.Generator stdlib.collections.abc.Hashable stdlib.collections.abc.ItemsView stdlib.collections.abc.Iterable stdlib.collections.abc.Iterator stdlib.collections.abc.KeysView stdlib.collections.abc.Mapping stdlib.collections.abc.MappingView stdlib.collections.abc.MutableMapping stdlib.collections.abc.MutableSequence stdlib.collections.abc.MutableSet stdlib.collections.abc.Reversible stdlib.collections.abc.Sequence stdlib.collections.abc.Set stdlib.collections.abc.Sized stdlib.collections.abc.ValuesView
from collections import abc


class Stream:
    def __aiter__(self):
        return self

    async def __anext__(self):
        raise StopAsyncIteration

    async def asend(self, value):
        return value

    async def athrow(self, error):
        raise error

    async def aclose(self):
        pass


class Reader:
    def __await__(self):
        return iter(())

    def send(self, item):
        return item

    def throw(self, error):
        raise error

    def close(self):
        pass

    def __iter__(self):
        return self

    def __next__(self):
        raise StopIteration

    def __call__(self):
        return self


for interface in (abc.AsyncGenerator, abc.AsyncIterable, abc.AsyncIterator, abc.Awaitable,
                  abc.Coroutine, abc.Generator, abc.Iterator, abc.Callable):
    print(interface.__name__, isinstance(Stream(), interface), isinstance(Reader(), interface),
          isinstance(0, interface))

mapping = {'a': 1}
for interface in (abc.Buffer, abc.ByteString, abc.Collection, abc.Container, abc.Hashable,
                  abc.Iterable, abc.Mapping, abc.MutableMapping, abc.MappingView, abc.ItemsView,
                  abc.KeysView, abc.ValuesView, abc.MutableSequence, abc.MutableSet, abc.Reversible,
                  abc.Sequence, abc.Set, abc.Sized):
    print(interface.__name__, [isinstance(value, interface) for value in
          (b'a', bytearray(b'b'), [1], {2}, mapping, mapping.keys(), mapping.items(), mapping.values(), 1)])
