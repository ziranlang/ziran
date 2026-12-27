# Covers: stdlib.re.A stdlib.re.ASCII stdlib.re.DOTALL stdlib.re.I stdlib.re.IGNORECASE stdlib.re.L stdlib.re.LOCALE stdlib.re.M stdlib.re.MULTILINE stdlib.re.NOFLAG stdlib.re.RegexFlag stdlib.re.RegexFlag.ASCII stdlib.re.RegexFlag.DEBUG stdlib.re.RegexFlag.DOTALL stdlib.re.RegexFlag.IGNORECASE stdlib.re.RegexFlag.LOCALE stdlib.re.RegexFlag.MULTILINE stdlib.re.RegexFlag.UNICODE stdlib.re.RegexFlag.VERBOSE stdlib.re.RegexFlag.as_integer_ratio stdlib.re.RegexFlag.bit_count stdlib.re.RegexFlag.bit_length stdlib.re.RegexFlag.conjugate stdlib.re.RegexFlag.denominator stdlib.re.RegexFlag.from_bytes stdlib.re.RegexFlag.imag stdlib.re.RegexFlag.is_integer stdlib.re.RegexFlag.numerator stdlib.re.RegexFlag.real stdlib.re.RegexFlag.to_bytes stdlib.re.S stdlib.re.U stdlib.re.UNICODE stdlib.re.VERBOSE stdlib.re.X
import re

print(int(re.NOFLAG), int(re.I), int(re.IGNORECASE), int(re.M), int(re.MULTILINE))
print(int(re.S), int(re.DOTALL), int(re.X), int(re.VERBOSE), int(re.U), int(re.UNICODE))
print(int(re.A), int(re.ASCII), int(re.L), int(re.LOCALE))
print(int(re.RegexFlag.ASCII), int(re.RegexFlag.IGNORECASE), int(re.RegexFlag.LOCALE))
print(int(re.RegexFlag.MULTILINE), int(re.RegexFlag.DOTALL), int(re.RegexFlag.UNICODE))
print(int(re.RegexFlag.VERBOSE), int(re.RegexFlag.DEBUG))
mask = re.RegexFlag(re.A | re.I | re.M)
print(int(mask), re.RegexFlag.bit_count(mask), re.RegexFlag.bit_length(mask), re.RegexFlag.is_integer(mask))
print(re.RegexFlag.as_integer_ratio(mask), re.RegexFlag.conjugate(mask))
print(re.RegexFlag.real.__get__(mask), re.RegexFlag.imag.__get__(mask))
print(re.RegexFlag.numerator.__get__(mask), re.RegexFlag.denominator.__get__(mask))
network = re.RegexFlag.to_bytes(mask, 2, 'big')
print(network, int(re.RegexFlag.from_bytes(network, 'big')))
