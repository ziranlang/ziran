# Covers: stdlib.fractions
# Calls: stdlib.fractions.Fraction.conjugate
from fractions import Fraction as F
from math import ceil, floor

a, b = F(4, 7), F(-2, 3)
print(a + b, a - b, a * b, a / b, a // b, a % b, divmod(a, b))
print(3 + a, 3 - a, 3 * a, 3 / a, 3 // a, 3 % a, divmod(3, a))
print(a ** 3, b ** -2, (-b) ** F(2, 1), abs(b), pow(b, 3))
print(sum([a, b, F(1, 6)]), sorted([a, b, F(), F(5, 9)]))
print(a < 1, 0 < a, 1 >= b, 1 == F(1), F(1, 2) == 0.5, F(1, 10) == 0.1)
print(a.real, a.imag, a.conjugate(), int(b), float(F(3, 8)), floor(b), ceil(b))
print(hash(a), hash(b), hash(F(-1)), hash(F(1, 2)) == hash(0.5))
