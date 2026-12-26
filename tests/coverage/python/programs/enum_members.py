# Covers: stdlib.enum
# Calls: stdlib.enum.IntEnum
from enum import Enum, IntEnum, unique, auto
class Planet(Enum):
    MERCURY = (3.303e+23, 2.4397e6)
    EARTH = (5.976e+24, 6.37814e6)
    def __init__(self, mass, radius):
        self.mass = mass; self.radius = radius
    @property
    def gravity(self): return 6.67300E-11 * self.mass / (self.radius * self.radius)
    @classmethod
    def heavy(cls): return max(cls, key=lambda p: p.mass)
    @staticmethod
    def hi(): return 'hi'
print(Planet.EARTH.gravity, Planet.EARTH.value, Planet.heavy(), Planet.hi(), Planet.EARTH.mass)
class C(Enum):
    A = 1; B = 2; ALIAS = 1
    def __str__(self): return 'C!' + self.name
print(C.A, f'{C.B}', C.ALIAS, list(C), list(C.__members__), len(C), C.A in C, 2 in C, 5 in C, C.A != C.B, C.A == 1, hash(C.A) == hash(C.A), {C.A: 1})
try: C(9)
except ValueError as e: print(e)
try: C['Z']
except KeyError as e: print(repr(e))
try: C.A = 4
except AttributeError as e: print(e)
try:
    class D(C): Z = 3
except TypeError as e: print(e)
try:
    @unique
    class U(Enum): A = 1; B = 1
except ValueError as e: print(e)
F = Enum('F', 'x y z'); print(list(F), F.y.value, F.x)
G = IntEnum('G', {'a': 5, 'b': 6}); print(G.a + G.b, sorted(G, reverse=True))
class L(Enum):
    def _generate_next_value_(name, start, count, last): return name.lower()
    ONE = auto(); TWO = auto()
    @classmethod
    def _missing_(cls, v): return cls.ONE
print(L.TWO.value, L('q'))
class V(Enum):
    ADD = 1
    def __call__(self, a, b): return a + b
    def __lt__(self, o): return self.value < o.value
print(V.ADD(1, 2), isinstance(V.ADD, V), type(V.ADD), V.ADD.__class__ is V)
match C.A:
    case C.B: print('b')
    case C.A: print('a')
class Fl(float, Enum): PI = 3.0; E = 2.5
print(Fl.PI + 1, Fl.PI, Fl.PI.value, Fl.PI > Fl.E)
class T(tuple, Enum): A = (1, 2)
print(T.A[1], len(T.A), T.A.value)
import copy; print(copy.deepcopy(C.A) is C.A, copy.copy([C.A])[0] is C.A)
