# Covers: stdlib._typing stdlib.typing
from typing import TypeVar, Generic, get_origin, get_args
import _typing

T = TypeVar('T')
class Box(Generic[T]):
    value: T

    def __init__(self, value: T):
        self.value = value

    def get(self) -> T:
        return self.value

box = Box[int](9)
print(_typing.Generic is Generic, isinstance(box, Box), isinstance(box, Generic), box.get())
print(Box.__parameters__, get_origin(Box[int]) is Box, get_args(Box[str]))
print(get_origin(box.__orig_class__) is Box, get_args(box.__orig_class__))
print(get_origin(Box.__orig_bases__[0]) is Generic)
