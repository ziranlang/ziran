# Covers: stdlib.cmath
from cmath import sqrt, phase, isclose
from fractions import Fraction

class ComplexValue:
    def __complex__(self):
        return 3 + 4j

class RealValue:
    def __float__(self):
        return 2.25

print(sqrt(ComplexValue()), sqrt(RealValue()), sqrt(Fraction(9, 4)))
print(phase(ComplexValue()) == phase(3 + 4j))
print(isclose(3 + 4j, ComplexValue()), isclose(a=3, b=3.01, abs_tol=0.02))
print(isclose(1j, 1.00001j), isclose(1j, 1.00001j, rel_tol=0.001))
