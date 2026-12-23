# Covers: ClassDef
class Meta:
    who = "outer"
class A:
    y = 3
    class Base:
        def hi(self): return "hi"
    class Meta(Base):
        """Nested."""
        order = ["a", "b"]
        twice = order * 2
        class Deep:
            z = 1
            def m(self): return Meta.who
        def m(self): return self.order, Meta.who
    kind = Meta
    made = Meta()
    @staticmethod
    def new(): return A.Meta()
    def get(self): return self.Meta.order
class B(A):
    class Meta(A.Meta):
        order = ["c"]
print(A.Meta, A.Meta.__name__, A.Meta.__qualname__, A.Meta.Deep.__qualname__, A.Meta.m.__qualname__)
print(A.Meta().m(), A().get(), B().get(), B.Meta().hi(), A.kind is A.Meta, A.made.twice)
print(A.Meta.Deep().m(), A.new().hi(), isinstance(B.Meta(), A.Meta), issubclass(A.Meta, A.Base))
from enum import Enum
from dataclasses import dataclass
class Car:
    class Color(Enum):
        RED = 1
        BLUE = 2
    @dataclass
    class Part:
        name: str
        n: int = 2
    def __init__(self, c): self.c = c; self.p = self.Part("w")
c = Car(Car.Color.RED)
print(c.c.name, c.p.n, c.p.name, Car.Color.BLUE.value, Car.Color["BLUE"] is Car.Color.BLUE)
class E:
    class Error(Exception): pass
    class Sub(Error): pass
    def go(self): raise self.Sub("bad")
try: E().go()
except E.Error as e: print(type(e).__name__, e, type(e).__qualname__)
def outer():
    class L:
        class M: pass
    return L.M
print(outer())
import asyncio
class R:
    class C:
        async def go(self): return 5
        def gen(self): yield 1; yield 2
print(asyncio.run(R.C().go()), list(R.C().gen()))
print([f.__name__ for f in (len, print, sorted, int)], len("ab"), type(len).__name__ != "type")
print(sorted(["b", "A"], key=str.lower), list(map(abs, [-1])))
