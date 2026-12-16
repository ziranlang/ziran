# Covers: stdlib.dataclasses
from dataclasses import dataclass, field, fields, asdict, astuple, replace

try:
    @dataclass
    class WrongOrder:
        x: int = 1
        y: int
except TypeError as e:
    print(str(e))
try:
    @dataclass
    class Shared:
        items: list = []
except ValueError as e:
    print(str(e))
try:
    field(default=1, default_factory=int)
except ValueError as e:
    print(str(e))
try:
    @dataclass(order=True, eq=False)
    class NoOrder:
        pass
except ValueError as e:
    print(str(e))
for func in (fields, asdict, astuple, replace):
    try:
        func(1)
    except TypeError as e:
        print(str(e))
