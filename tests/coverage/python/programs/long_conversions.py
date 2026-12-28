# Covers: stdlib._pylong
import _pylong as long
import decimal


for width in (0, 4, 23, 67):
    print(long.compute_powers(width, 3, 4, show=True))
for literal in ('0', '   -1_234_567 ', '+007', '912_301', 'not a number'):
    try:
        print(long.str_to_int(literal))
    except ValueError as error:
        print(str(error))
for size in (255, 256, 257, 513, 2053, 4321):
    digits = '9' + '00123456789' * (size // 11 + 1)
    digits = digits[:size]
    value = long.int_from_string(digits + ' \t')
    print(size, value.bit_length(), value % 1000000007, long.int_to_decimal_string(value) == digits)
    divisor = (1 << 333) + 7
    for n, d in ((value, divisor), (-value, divisor), (value, -divisor), (-value, -divisor)):
        quotient, remainder = long.int_divmod(n, d)
        print(quotient * d + remainder == n, quotient % 997, remainder % 997)
with decimal.localcontext() as ctx:
    ctx.prec = 3
    for n in (0, -3, 10 ** 400 + 7, -(2 ** 998)):
        print(long.int_to_decimal(n) == decimal.Decimal(n), long.int_to_decimal_string(n) == str(n))
try:
    long.int_divmod(10, 0)
except ZeroDivisionError as error:
    print(error.args)
