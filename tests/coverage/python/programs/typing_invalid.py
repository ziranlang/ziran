# Covers: stdlib.typing
from typing import Generic, TypeVar, TypeVarTuple

T = TypeVar('T')
for value in (int, (T, T)):
    try:
        Generic[value]
    except TypeError as e:
        print(str(e))
try:
    TypeVar('V', int)
except TypeError as e:
    print(str(e))
try:
    TypeVar('W', int, str, bound=int)
except TypeError as e:
    print(str(e))
try:
    TypeVar('X', covariant=True, contravariant=True)
except ValueError as e:
    print(str(e))
