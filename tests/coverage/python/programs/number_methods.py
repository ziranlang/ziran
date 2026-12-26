# Covers: builtin.bool.as_integer_ratio builtin.bool.bit_count builtin.bool.bit_length builtin.bool.conjugate builtin.bool.denominator builtin.bool.from_bytes builtin.bool.imag builtin.bool.is_integer builtin.bool.numerator builtin.bool.real builtin.bool.to_bytes builtin.complex.conjugate builtin.complex.imag builtin.complex.real builtin.float.as_integer_ratio builtin.float.conjugate builtin.float.fromhex builtin.float.hex builtin.float.imag builtin.float.is_integer builtin.float.real builtin.int.as_integer_ratio builtin.int.bit_count builtin.int.bit_length builtin.int.conjugate builtin.int.denominator builtin.int.from_bytes builtin.int.imag builtin.int.is_integer builtin.int.numerator builtin.int.real builtin.int.to_bytes
"""Check inherited integer, boolean and complex descriptors and conversion results."""
number = -(2**80 + 5)
print(int.bit_length(number), int.bit_count(number), int.is_integer(number))
print(int.as_integer_ratio(number), int.conjugate(number))
print(int.real.__get__(number), int.imag.__get__(number), int.numerator.__get__(number), int.denominator.__get__(number))
print(int.from_bytes(int.to_bytes(number, 12, 'little', signed=True), 'little', signed=True))
print(bool.bit_length(True), bool.bit_count(False), bool.is_integer(True))
print(bool.as_integer_ratio(True), bool.conjugate(False))
print(bool.real.__get__(True), bool.imag.__get__(True), bool.numerator.__get__(True), bool.denominator.__get__(True))
print(bool.to_bytes(True, 2), bool.from_bytes(b'\x00'), bool.from_bytes(b'\x80', signed=True))
value = float.fromhex('-0x1.8p+2')
print(float.hex(value), float.as_integer_ratio(value), float.is_integer(value), float.conjugate(value))
print(float.real.__get__(value), float.imag.__get__(value))
z = complex(1.25, -3.5)
print(complex.real.__get__(z), complex.imag.__get__(z), complex.conjugate(z))
for operation in (lambda: bool.bit_length(13), lambda: int.imag.__get__(3.5),
                  lambda: float.real.__get__(0), lambda: complex.real.__get__(False)):
    try:
        print(operation())
    except TypeError as error:
        print(str(error))
