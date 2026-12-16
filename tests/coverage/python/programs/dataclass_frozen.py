# Covers: stdlib.dataclasses
from dataclasses import dataclass, FrozenInstanceError, replace

@dataclass(frozen=True, order=True, slots=True)
class Point:
    x: int
    y: int = 0

p = Point(2, 3)
q = replace(p, y=4)
print(Point.__slots__, p < q, p <= q, p > q, q >= p, p == Point(x=2, y=3))
print(hash(p) == hash((2, 3)), hash(q) == hash((2, 4)))
try:
    p.x += 1
except FrozenInstanceError as e:
    print(type(e).__name__, isinstance(e, AttributeError), str(e))
try:
    del p.y
except AttributeError as e:
    print(type(e).__name__, str(e))
try:
    setattr(q, 'color', 'blue')
except TypeError as e:
    print(str(e))
print(p, q, sorted([q, p]))
