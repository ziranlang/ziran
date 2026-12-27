# Covers: stdlib.typing.clear_overloads stdlib.typing.dataclass_transform stdlib.typing.no_type_check_decorator stdlib.typing.reveal_type
import io
import sys
import typing as t

@t.overload
def identity(value: int) -> int: ...

@t.overload
def identity(value: str) -> str: ...

def identity(value):
    return value

print(len(t.get_overloads(identity)), identity('real'))
print(t.clear_overloads(), t.get_overloads(identity))

@t.dataclass_transform(frozen_default=True, kw_only_default=True, order_default=True)
def model(cls):
    return cls

print(model.__dataclass_transform__)

@t.no_type_check_decorator
def skip(func):
    return func

@skip
def fn(text: str) -> int:
    return len(text)

print(t.get_type_hints(fn), fn.__no_type_check__, fn('hello'))
value = [1, 2]

saved = sys.stderr
sys.stderr = io.StringIO()
try:
    print(sys.__stderr__ is saved, sys.stderr is saved)
    print(t.reveal_type(value) is value, repr(sys.stderr.getvalue()))
finally:
    sys.stderr = saved
print(sys.stderr is saved)
