# Covers: stdlib._typing stdlib.typing TypeAlias
# Calls: stdlib.typing.TypeAliasType
from typing import TypeAliasType, TypeVar, get_args, get_origin
import _typing

type Count = int
type Pair[T] = tuple[T, T]
type Sized[T: int = int] = list[T]
print(_typing.TypeAliasType is TypeAliasType, type(Count) is TypeAliasType, Count.__value__)
print(Pair, Pair.__module__, Pair.__type_params__, Pair.__value__, Pair.__value__ is Pair.__value__)
print(get_origin(Pair[str]) is Pair, get_args(Pair[str]), Pair[str])
print(Sized.__type_params__[0].__bound__, Sized.__type_params__[0].__default__)
U = TypeVar('U')
Alias = TypeAliasType('Alias', list[U], type_params=(U,))
print(Alias, Alias.__value__, Alias.__parameters__, Alias[int])
