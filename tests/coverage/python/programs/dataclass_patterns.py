# Covers: stdlib.dataclasses MatchClass MatchMapping
from dataclasses import dataclass, field

@dataclass
class Point:
    x: int
    y: int
    tag: str = field(kw_only=True, default='p')

@dataclass
class Pixel(Point):
    color: str = 'red'

for value in [Point(1, 2), Pixel(3, 4, 'blue'), {'p': Point(9, 10), 'a': 3}, 0, 'test', None]:
    match value:
        case Point(absent=_):
            print('missing attribute')
        case Point(a, b, tag='p'):
            print(a, b)
        case {'p': Point(a, b), **rest}:
            rest['z'] = 6
            print(a, b, rest, value)
        case int(k) | str(k):
            print('scalar', k)
        case _:
            print('other')
try:
    match Point(1, 2):
        case Point(_, _, _):
            print('too many')
except TypeError as e:
    print(str(e))
try:
    match Point(1, 2):
        case Point(_, x=_):
            print('duplicate')
except TypeError as e:
    print(str(e))
