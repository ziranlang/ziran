# Covers: ClassDef
# count
class A:
    count = 0
    names = []
    def __init__(self): A.count += 1; self.names.append(self.count)
a = A(); b = A()
class B(A): pass
print(a.count, b.count, A.count, a.names, B().count, B.count, a.count)

# later attr
class A:
    def f(self): return 'A.f'
class B(A): pass
a = A(); b = B()
A.extra = 5; print(a.extra, B.extra, b.extra); A.f = lambda self: 'new'; print(a.f(), b.f(), B().f())
setattr(A, 'later', 3); print(a.later); delattr(A, 'later'); print(hasattr(a, 'later'))

# shadow
class A: count = 0
a = A(); a.count = 99; print(a.count, A.count); del a.count; print(a.count)

# dict
class A:
    k = 1
    def __init__(self): self.b = 2.0; self.a = 1
    def f(self): pass
a = A(); print(a.__dict__, vars(a), A.__dict__['k'], 'f' in A.__dict__, a.__dict__ == {'b': 2, 'a': 1}); a.__dict__['z'] = 5; print(a.z); a.__dict__.update(q=1); print(a.q, sorted(vars(a)))

# class of
class A: pass
a = A(); print(a.__class__.__name__, a.__class__ is A, type(a) is A, type(a), A, type(A), getattr(a, 'zz', 1), hasattr(a, 'zz'))

# property
class P:
    def __init__(self): self._x = 1
    @property
    def x(self):
        "doc"
        return self._x
    @x.setter
    def x(self, v): self._x = v * 2
    @x.deleter
    def x(self): self._x = None
class Q(P):
    @property
    def x(self): return super().x + 100
p = P(); p.x = 5; print(p.x, Q().x); del p.x; print(p.x, P.x.__doc__)
try: Q().x = 4
except AttributeError as e: print(e)

# static class
class P:
    @staticmethod
    def s(a): return a + 1
    @classmethod
    def c(cls, a): return cls.__name__, a
class Q(P):
    @classmethod
    def c(cls, a): return super().c(a) + ('Q',)
    @staticmethod
    def s(a): return P.s(a) * 2
p = P(); q = Q(); print(P.s(1), p.s(1), P.c(1), Q.c(2), q.c(3), q.s(4), p.c(1))

# slots
class S:
    __slots__ = ('a',)
    def __init__(self): self.a = 1
s = S(); print(s.a)
try: s.b = 2
except AttributeError as e: print(e)

# new
class N:
    one = None
    def __new__(cls, *a):
        if cls.one is None: cls.one = super().__new__(cls)
        return cls.one
    def __init__(self, v=0): self.v = v
print(N(1) is N(2), N(3).v)
class X:
    def __new__(cls, a): o = object.__new__(cls); o.a = a; return o
print(X(3).a)

# special
class G:
    def __getattr__(self, n): return n * 2
    def __call__(self, x): return x + 1
    def __len__(self): return 3
    def __repr__(self): return 'G!'
print(G().abc, G()(1), len(G()), bool(G()), str(G()), f'{G()}', [G()], callable(G()))

# getattribute
class W:
    def __getattribute__(self, n): return 'got ' + n
print(W().q)

# descriptor
class D1:
    def __get__(self, o, t=None): return (o is None, t.__name__)
    def __set__(self, o, v): o.__dict__['k'] = v
    def __set_name__(self, owner, name): self.name = name
class D2: d = D1()
x = D2(); print(x.d, D2.d); x.d = 7; print(x.__dict__, D2.__dict__['d'].name)

# init subclass
class I:
    def __init_subclass__(cls, tag=None, **k): cls.tag = tag
class J(I, tag='hey'): pass
print(J.tag)

# exception
class E1(Exception): pass
class E2(E1):
    def __init__(self, a, b): super().__init__(a, b); self.b = b
try: raise E2(1, 2)
except E1 as e: print(e.b, str(e), e.args, repr(e))

# mro
class A: 'text'
class B(A): pass
print(A.__mro__, B.__bases__, B.__name__, A.__doc__, A.__module__, B.mro(), object.__name__, issubclass(B, (int, A)), Exception.__mro__, bool.__mro__, A.__bases__)

# alias
class C2:
    def a(self): return self.b()
    def b(self): return 1
    c = a
print(C2().c(), C2.a(C2()), C2.c.__name__)

# eq hash
class M:
    def __eq__(self, o): return True
try: hash(M())
except TypeError as e: print(e)
class H:
    def __init__(self, v): self.v = v
    def __eq__(self, o): return self.v == o.v
    def __hash__(self): return hash(self.v)
print({H(1): 2}[H(1)], H(1) in {H(1)}, len({H(1), H(1), H(2)}), H(1) != H(2))

# body statements
class K:
    x = 1
    y = x + 1
    if y > 1: z = 'yes'
    for i in range(3): w = i
    l = [j for j in range(y)]
    a, b = 1, 2
    try: q = int('x')
    except ValueError: q = 0
    def m(self, d=x): return d
    print('in body', x)
    x += 5
print(K.y, K.z, K.w, K.i, K.l, K().m(), K.a, K.b, K.q, K.x)

# dynamic type
class A:
    def f(self): return 1
D = type('Dyn', (A,), {'q': 5, 'g': lambda self: self.q}); print(D().g(), D().f(), D.__name__, type(D()))

# two bases
class A:
    def f(self): return 'A'
    def __init__(self): self.a = 1
class B(A):
    def f(self): return 'B' + super().f()
    def __init__(self): super().__init__(); self.b = 1
class C(A):
    def f(self): return 'C' + super().f()
    def __init__(self): super().__init__(); self.c = 1
class D(B, C):
    def f(self): return 'D' + super().f()
d = D(); print(d.f(), vars(d), D.__mro__, isinstance(d, C), issubclass(D, A), D.__bases__, B().f())

# mixin
class Mix:
    def hello(self): return 'hi ' + self.name
class Base:
    def __init__(self, name): self.name = name
class U(Mix, Base): pass
class V(Base, Mix):
    x = 1
print(U('a').hello(), V('b').hello(), V.x)

# bad mro
class A: pass
class B(A): pass
try:
    class C(A, B): pass
except TypeError as e: print(str(e).split('\n')[0])

# super args
class A:
    def f(self, x): return x
    v = 7
class B(A):
    v = 8
    def f(self, x): return super(B, self).f(x) + 1, super().v, A.f(self, 5)
    g = lambda self: self.v
b = B(); print(b.f(1), super(B, b).f(3), b.g())

# super in nested
class A:
    def items(self): return [1, 2]
class B(A):
    def items(self): return [x for x in super().items()] + [y() for y in [lambda: 3]]
print(B().items())

# multi inherit exceptions
class E(ValueError, KeyError): pass
try: raise E('a')
except KeyError as e: print(type(e).__name__, isinstance(e, ValueError), str(e), e.args)
class Base1(Exception):
    code = 1
    def __str__(self): return f'{self.code}:{self.args}'
class Other: 
    def info(self): return self.code
class F(Base1, Other): code = 2
try: raise F(5) from None
except Base1 as e: print(e, e.info(), repr(e))

# abstract
from abc import ABC, abstractmethod
class Sh(ABC):
    @abstractmethod
    def area(self): ...
    def d(self): return self.area() * 2
class Sq(Sh):
    def area(self): return 4
print(Sq().d(), isinstance(Sq(), Sh))
try: Sh()
except TypeError as e: print(e)
class Mx: pass
class Z(Mx, Sh):
    def area(self): return 1
print(Z().d())

# iter class
class R:
    def __init__(self, n): self.n = n
    def __iter__(self):
        for i in range(self.n): yield i
    def __getitem__(self, i): return i * 2
    def __contains__(self, x): return x == 7
r = R(3); print(list(r), r[4], 7 in r, 8 in r, [*r], sum(r), max(r), dict(zip(r, 'abc')), sorted(r, reverse=True))

# context
class T:
    def __enter__(self): print('in'); return self
    def __exit__(self, t, v, tb): print('out', t and t.__name__, v); return True
with T() as x: raise ValueError('q')
with T(), T(): pass

# metaclass
class M(type):
    def __new__(m, name, bases, ns): ns['added'] = 1; return super().__new__(m, name, bases, ns)
    def __call__(cls, *a): print('call'); return super().__call__(*a)
    def reg(cls): return cls.__name__
class A(metaclass=M):
    def __init__(self, x): self.x = x
print(A(3).x, A.added, A.reg(), type(A).__name__)

# dataclasses1
from dataclasses import dataclass, field
@dataclass
class A:
    x: int
    y: float = 2.0
    z: list = field(default_factory=list)
    def s(self): return self.x + self.y
@dataclass(order=True, frozen=True)
class B: a: int; b: str = 'q'
class Mi:
    def hi(self): return 'hi'
@dataclass
class C(A, Mi): w: int = 5
print(A(1), A(1) == A(1), A(1).s(), B(1) < B(2), sorted([B(2), B(1)]), C(1), C(1).hi(), hash(B(1)) == hash(B(1)))
try: B(1).a = 3
except Exception as e: print(type(e).__name__, e)

# enums
from enum import Enum, IntEnum, Flag, auto
class Co(Enum):
    RED = 1; BLUE = 2
    def low(self): return self.name.lower()
class St(str, Enum): A = 'a'; B = 'b'
class Nu(IntEnum): ONE = 1; TWO = 2
print(Co.RED, Co(2), Co['RED'].low(), list(Co), Co.RED is Co(1), St.A == 'a', St.A.value, St('b'), Nu.TWO + 1, Nu.ONE < Nu.TWO, repr(Co.RED), isinstance(St.A, str), St.A.upper())

# nested scope
def make(n):
    class L:
        k = n
        def g(self): return n + self.k
    return L
print(make(3)().g(), make(4).k, make(1).__qualname__)

# del attr
class A:
    def __setattr__(self, k, v): print('set', k); object.__setattr__(self, k, v)
    def __delattr__(self, k): print('del', k); super().__delattr__(k)
a = A(); a.x = 1; print(a.x); del a.x; print(hasattr(a, 'x'))

# operators
class V:
    def __init__(self, x): self.x = x
    def __add__(s, o): return V(s.x + (o.x if isinstance(o, V) else o))
    __radd__ = __add__
    def __neg__(s): return V(-s.x)
    def __repr__(s): return f'V({s.x})'
print(V(1) + V(2), V(1) + 5, 5 + V(1), -V(1), sum([V(1), V(2)]))
