# Covers: stdlib.typing
from typing import TypeVar, Generic, get_args, get_origin, get_type_hints
T = TypeVar('T')
U = TypeVar('U')
type Pair[X] = tuple[X, X]
class GenericBox(Generic[T]):
    pass
class Plain:
    pass

def plain():
    pass
print(Plain.__type_params__, plain.__type_params__)
for ty in [list[T], tuple[T, T, U], dict[str, list[U]], Pair[T], list[Pair[U]], list[int], tuple[GenericBox[T], U]]:
    print(ty, ty.__parameters__)
    if len(ty.__parameters__) == 1:
        print(ty[int], ty[int].__parameters__)
    if len(ty.__parameters__) == 2:
        print(ty[int, str], ty[int, str].__parameters__)

for ty in (list[int], tuple[T, U], GenericBox[T]):
    for args in (str, (int, int, int)):
        try:
            print(ty[args])
        except TypeError as error:
            print(str(error))
