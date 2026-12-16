# Covers: stdlib.typing TypeAlias
from typing import get_args

T = 'outside'
type Left[T] = list[T]
type Right[T] = tuple[T, T]

def pick[T](x: T) -> T:
    return x

class Holder[T]:
    def read(self, value: T) -> T:
        return value

print(T, pick('x'), Holder[int]().read(5))
print(Left.__type_params__[0] is Right.__type_params__[0])
print(get_args(Left.__value__)[0] is Left.__type_params__[0])
print(pick.__annotations__['return'] is pick.__type_params__[0])
print(Holder.read.__annotations__['return'] is Holder.__type_params__[0])
