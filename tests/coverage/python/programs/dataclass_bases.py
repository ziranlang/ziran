# Covers: stdlib.dataclasses stdlib.dataclasses.InitVar stdlib.dataclasses.KW_ONLY stdlib.functools.total_ordering stdlib.typing.ClassVar
# Calls: stdlib.dataclasses.asdict stdlib.dataclasses.astuple stdlib.dataclasses.dataclass stdlib.dataclasses.field stdlib.dataclasses.fields stdlib.dataclasses.is_dataclass stdlib.dataclasses.replace
from dataclasses import dataclass, field, asdict, astuple, replace, fields, is_dataclass, InitVar, KW_ONLY
from typing import ClassVar
from functools import total_ordering
@dataclass
class Base:
    id: int
    tags: list = field(default_factory=list)
    count: ClassVar[int] = 0
    def describe(self): return f'{type(self).__name__}#{self.id}'
@dataclass
class Named:
    name: str = 'n'
    def hello(self): return 'hello ' + self.name
@dataclass
class Both(Named, Base):
    extra: float = 1.0
    def __post_init__(self): self.total = self.id * 2
    def describe(self): return super().describe() + '!'
print([f.name for f in fields(Both)])
b = Both(3, name='q'); print(b, b.describe(), b.hello(), b.total, asdict(b), astuple(b))
print(replace(b, id=9), b == Both(3, name='q'), b != b, is_dataclass(Both), is_dataclass(b))
@dataclass(order=True, frozen=True)
class Ver:
    major: int; minor: int = 0
    @classmethod
    def parse(cls, s): return cls(*map(int, s.split('.')))
    @property
    def text(self): return f'{self.major}.{self.minor}'
print(Ver.parse('1.2') < Ver.parse('1.10'), sorted([Ver(2), Ver(1, 5)]), {Ver(1): 'a'}[Ver(1)], Ver(1, 2).text, hash(Ver(1)) == hash(Ver(1)))
try: Ver(1).major = 3
except Exception as e: print(type(e).__name__, e)
@dataclass(slots=True)
class Sl: a: int; b: int = 2
s = Sl(1); print(s, s.b)
try: s.z = 1
except AttributeError as e: print(e)
@dataclass
class W:
    a: int
    f: InitVar[int] = 5
    _: KW_ONLY = None
    k: int = 7
    def __post_init__(self, f): self.a += f
print(W(1), W(1, 2, k=3))
@dataclass(eq=False)
class N: a: int = 1
print(N() == N(), hash(N()) is not None)
@dataclass
class Tree:
    left: 'Tree' = None
    val: int = 0
    def __repr__(self): return f'T({self.val})'
print(Tree(Tree(val=1), 2))
@total_ordering
class O:
    def __init__(s, v): s.v = v
    def __eq__(s, o): return s.v == o.v
    def __lt__(s, o): return s.v < o.v
print(O(1) <= O(1), O(2) > O(1), O(1) >= O(2))
