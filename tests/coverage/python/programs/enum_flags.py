# Covers: stdlib.enum
from enum import Enum, IntEnum, Flag, IntFlag, StrEnum, auto, unique, member, nonmember
class P(Flag):
    R = auto(); W = auto(); X = auto()
    RW = R | W
print(P.R | P.X, repr(P.R | P.W), list(P), P.RW in P.RW, P.R in P.RW, ~P.R, P.R & P.W, bool(P.R & P.W), len(P.RW), list(P.RW), P(3), P(5), P['R'], P.R.value, (P.R|P.X).name)
class I(IntFlag):
    A = 1; B = 2; C = 4
print(I.A | I.B, I.A | 8, repr(I.A | I.C), I.A + 1, I(7), ~I.A, I.A == 1, isinstance(I.A, int))
class S(StrEnum):
    ONE = auto(); TWO = 'zwei'
print(S.ONE, S.TWO, repr(S.TWO), S.TWO.upper(), S.ONE + 'x', f'{S.TWO:>6}', S('zwei'), S.ONE == 'one', {S.ONE: 1}['one'])
try: P(99)
except ValueError as e: print(e)
