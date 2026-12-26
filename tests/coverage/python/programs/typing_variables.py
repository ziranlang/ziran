# Covers: stdlib.typing
# Calls: stdlib.typing.assert_type
from typing import NewType, TypeVar, Literal, assert_type, TYPE_CHECKING, get_args

UserId = NewType('UserId', int)
T = TypeVar('T', int, str)
V = TypeVar('V', bound=int, covariant=True)
value = UserId(100)
print(UserId.__name__, UserId.__supertype__ is int, value, assert_type(value, UserId) is value)
print(T.__name__, T.__constraints__, T.__bound__, T.__covariant__)
print(V.__name__, V.__constraints__, V.__bound__, V.__covariant__)
print(TYPE_CHECKING, get_args(Literal[True, 1, False, 0, 1]))
