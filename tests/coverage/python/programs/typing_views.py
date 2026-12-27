# Covers: stdlib.typing.AsyncContextManager stdlib.typing.AsyncGenerator stdlib.typing.AsyncIterable stdlib.typing.AsyncIterator stdlib.typing.ByteString stdlib.typing.ChainMap stdlib.typing.Collection stdlib.typing.Container stdlib.typing.Coroutine stdlib.typing.FrozenSet stdlib.typing.Hashable stdlib.typing.IO stdlib.typing.ItemsView stdlib.typing.KeysView stdlib.typing.MappingView stdlib.typing.Match stdlib.typing.MutableMapping stdlib.typing.MutableSequence stdlib.typing.MutableSet stdlib.typing.Pattern stdlib.typing.Reversible stdlib.typing.Set stdlib.typing.Sized stdlib.typing.SupportsBytes stdlib.typing.SupportsComplex stdlib.typing.SupportsRound stdlib.typing.Type stdlib.typing.ValuesView
import typing as t

for alias in (t.AsyncContextManager[int], t.AsyncGenerator[int, str], t.AsyncIterable[str],
              t.AsyncIterator[str], t.ChainMap[str, int], t.Collection[str], t.Container[bytes],
              t.Coroutine[float, int, str], t.FrozenSet[str], t.ItemsView[str, int],
              t.KeysView[str], t.MappingView[bytes], t.Match[bytes], t.MutableMapping[int, str],
              t.MutableSequence[int], t.MutableSet[int], t.Pattern[str], t.Reversible[str],
              t.Set[int], t.Type[int], t.ValuesView[bytes], t.IO[str]):
    print(alias, t.get_args(alias))
print(isinstance((), t.Hashable), isinstance([], t.Hashable), isinstance({}, t.Sized))
print(isinstance(b'x', t.ByteString), isinstance('abc', t.ByteString))
print(isinstance([1], t.MutableSequence), isinstance({}, t.MutableMapping), isinstance(set(), t.MutableSet))
print(isinstance(bytes(4), t.SupportsBytes), isinstance('x', t.SupportsBytes))
print(isinstance(1+2j, t.SupportsComplex), isinstance(1.25, t.SupportsRound))
for alias in (t.ContextManager[int], t.AsyncContextManager[str, bool], t.Generator[int],
              t.Generator[int, str], t.AsyncGenerator[str]):
    print(alias, t.get_args(alias))
for generic in (t.ContextManager, t.AsyncContextManager, t.Generator, t.AsyncGenerator):
    for args in ((), (int, int, int, int)):
        try:
            print(generic[args])
        except TypeError as exc:
            print(str(exc))
