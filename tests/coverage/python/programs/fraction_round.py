# Covers: stdlib.fractions
# Calls: stdlib.fractions.Fraction.limit_denominator
from fractions import Fraction

for q in (Fraction(5, 2), Fraction(-7, 2), Fraction(1, 8), Fraction(-3, 8), Fraction(345, 10)):
    print(round(q), round(q, 0), round(q, 2), round(q, -1))
    print(q.limit_denominator(1), q.limit_denominator(4))
pi = Fraction('3.141592653589793')
print(pi.limit_denominator(), pi.limit_denominator(max_denominator=1000))
print(Fraction(2**97 + 1, 3) * 9, Fraction(1, 10**30) + 1)
