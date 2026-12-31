# Covers: stdlib._pylong stdlib.sys.set_int_max_str_digits
import _pylong
import sys


old = sys.get_int_max_str_digits()
try:
    sys.set_int_max_str_digits(640)
    for size in (640, 641, 999, 1000, 1001, 2048, 2049):
        digits = '1' + '0' * (size - 1)
        try:
            print(size, _pylong.int_from_string(digits) == 10 ** (size - 1))
        except ValueError as error:
            print(size, str(error))
        try:
            print(size, _pylong.int_to_decimal_string(10 ** (size - 1)) == digits)
        except ValueError as error:
            print(size, str(error))
finally:
    sys.set_int_max_str_digits(old)
