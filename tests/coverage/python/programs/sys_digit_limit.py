# Covers: stdlib.sys.set_int_max_str_digits stdlib.sys.get_int_max_str_digits
import sys


class Limit:
    def __index__(self):
        return sys.int_info.str_digits_check_threshold


def invoke(fn, *args, **kwargs):
    try:
        result = fn(*args, **kwargs)
        print(result if result is None else type(result).__name__, sys.get_int_max_str_digits())
    except (TypeError, ValueError, OverflowError) as exc:
        print(type(exc).__name__, str(exc), sys.get_int_max_str_digits())


old = sys.get_int_max_str_digits()
try:
    print(old, sys.int_info.default_max_str_digits, sys.int_info.str_digits_check_threshold)
    set_limit = sys.set_int_max_str_digits
    for value in [639, -1, True, 1.5, '640', None, 2**31, -2**31-1, 2**80, Limit()]:
        invoke(set_limit, value)
    invoke(set_limit)
    invoke(set_limit, 640, 650)
    invoke(set_limit, maxdigits=640)
    invoke(set_limit, digits=640)
    invoke(sys.get_int_max_str_digits, 1)
    invoke(sys.get_int_max_str_digits, value=1)
    for text in ['9' * 640, '1' * 641, '0' * 641, b'9' * 641, '-1' + '_2' * 640, '٣' * 641]:
        invoke(int, text)
    for base in (0, 2, 3, 4, 8, 10, 16, 32, 36):
        invoke(int, '1' * 641, base)
    invoke(int, '1' * 641 + 'z', 3)
    value = 10 ** 640
    print(len(str(value - 1)), len(hex(value)), len(bin(value)))
    for fn in (str, repr):
        invoke(fn, -value)
    invoke(format, value, 'd')
    invoke(lambda n: '%d' % n, value)
    invoke(lambda n: f'{n}', value)
    invoke(format, value, 'x')
    invoke(set_limit, 641)
    print(len(str(-value)), int('1' + '0' * 640) == value)
    invoke(set_limit, 0)
    print(len(str(int('1' * 4400))))
finally:
    sys.set_int_max_str_digits(old)
print(sys.get_int_max_str_digits())
