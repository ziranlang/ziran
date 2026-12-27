# Covers: stdlib.fractions.Fraction
# Reads: stdlib.fractions.Fraction.denominator stdlib.fractions.Fraction.imag stdlib.fractions.Fraction.numerator stdlib.fractions.Fraction.real
from fractions import Fraction

for ratio in (Fraction(-6, -10), Fraction(9, -6), Fraction(0, 25), Fraction('1.25')):
    print(ratio.numerator, ratio.denominator, ratio.real, ratio.imag, ratio.real is ratio)
