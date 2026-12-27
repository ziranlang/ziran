# Covers: stdlib.numbers.Complex stdlib.numbers.Complex.real stdlib.numbers.Complex.imag stdlib.numbers.Complex.conjugate stdlib.numbers.Real.real stdlib.numbers.Real.imag stdlib.numbers.Real.conjugate stdlib.numbers.Rational.real stdlib.numbers.Rational.imag stdlib.numbers.Rational.conjugate stdlib.numbers.Rational.numerator stdlib.numbers.Rational.denominator stdlib.numbers.Integral stdlib.numbers.Integral.real stdlib.numbers.Integral.imag stdlib.numbers.Integral.conjugate stdlib.numbers.Integral.numerator stdlib.numbers.Integral.denominator
from numbers import Complex, Real, Rational, Integral


class Signed:
    def __init__(self, value):
        self.value = value

    def __pos__(self):
        print('positive', self.value)
        return self.value


print(isinstance(3j, Complex), issubclass(int, Integral), issubclass(float, Integral))
for value in (Signed(-41), 17, True):
    print(Real.real.__get__(value), Real.imag.__get__(value), Real.conjugate(value))
    print(Rational.real.__get__(value), Rational.imag.__get__(value), Rational.conjugate(value))
    print(Integral.real.__get__(value), Integral.imag.__get__(value), Integral.conjugate(value))
    print(Integral.numerator.__get__(value), Integral.denominator.__get__(value))
for operation in (lambda: Complex.real.__get__(1j), lambda: Complex.imag.__get__(1j),
                  lambda: Complex.conjugate(1j), lambda: Rational.numerator.__get__(1),
                  lambda: Rational.denominator.__get__(1)):
    try:
        print(operation())
    except NotImplementedError as error:
        print(type(error).__name__, error.args)
