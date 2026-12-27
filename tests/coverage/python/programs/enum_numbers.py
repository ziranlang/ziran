# Covers: stdlib.enum.EnumMeta stdlib.enum.EnumMeta.mro stdlib.enum.EnumType stdlib.enum.EnumType.mro stdlib.enum.IntEnum.as_integer_ratio stdlib.enum.IntEnum.bit_count stdlib.enum.IntEnum.bit_length stdlib.enum.IntEnum.conjugate stdlib.enum.IntEnum.denominator stdlib.enum.IntEnum.from_bytes stdlib.enum.IntEnum.imag stdlib.enum.IntEnum.is_integer stdlib.enum.IntEnum.numerator stdlib.enum.IntEnum.real stdlib.enum.IntEnum.to_bytes stdlib.enum.IntFlag stdlib.enum.IntFlag.as_integer_ratio stdlib.enum.IntFlag.bit_count stdlib.enum.IntFlag.bit_length stdlib.enum.IntFlag.conjugate stdlib.enum.IntFlag.denominator stdlib.enum.IntFlag.from_bytes stdlib.enum.IntFlag.imag stdlib.enum.IntFlag.is_integer stdlib.enum.IntFlag.numerator stdlib.enum.IntFlag.real stdlib.enum.IntFlag.to_bytes
import enum as e


class Size(e.IntEnum):
    SHORT = 5
    LONG = 13


class Access(e.IntFlag):
    READ = 1
    WRITE = 2


n = Size.LONG
print(e.IntEnum.bit_length(n), e.IntEnum.bit_count(n), e.IntEnum.is_integer(n))
print(e.IntEnum.conjugate(n), e.IntEnum.as_integer_ratio(n), e.IntEnum.to_bytes(n, 2, 'little'))
print(e.IntEnum.real.__get__(n), e.IntEnum.imag.__get__(n))
print(e.IntEnum.numerator.__get__(n), e.IntEnum.denominator.__get__(n))
print(Size.from_bytes(b"\x05") is Size.SHORT)
f = Access.READ | Access.WRITE
print(e.IntFlag.bit_length(f), e.IntFlag.bit_count(f), e.IntFlag.is_integer(f))
print(e.IntFlag.conjugate(f), e.IntFlag.as_integer_ratio(f), e.IntFlag.to_bytes(f, 2, 'big'))
print(e.IntFlag.real.__get__(f), e.IntFlag.imag.__get__(f))
print(e.IntFlag.numerator.__get__(f), e.IntFlag.denominator.__get__(f))
print(Access.from_bytes(b'\x03') is f)
print([x.__name__ for x in e.EnumType.mro(Size)])
print([x.__name__ for x in e.EnumMeta.mro(Access)])
for factory in (e.IntEnum.from_bytes, e.IntFlag.from_bytes):
    try:
        factory(b'\x01')
    except TypeError as error:
        print(type(error).__name__, str(error))
