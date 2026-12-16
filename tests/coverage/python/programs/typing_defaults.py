# Covers: stdlib._typing stdlib.typing
from typing import TypeVar, Generic, get_args, get_origin
from _typing import TypeVarTuple, ParamSpec

K = TypeVar('K')
V = TypeVar('V', default=str)

class Table(Generic[K, V]):
    pass

print(get_args(Table[int]), get_args(Table[int, bool]))
print(Table[int] is Table[int], Table[int] == Table[int, str])
print(get_origin(Table[int]()) is None)
P = ParamSpec('P')
Ts = TypeVarTuple('Ts')
print(P.args == P.args, P.args is P.args, P.kwargs == P.args, Ts.__name__)
print(Table.__parameters__, Table.__type_params__)
