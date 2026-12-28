# Covers: stdlib.types.CodeType
# Calls: stdlib.types.CodeType.co_lines stdlib.types.CodeType.co_positions
import types


def keep(fn):
    return fn


class Example:
    @keep
    def divide(self, value):
        try:
            return (21 +
                    9) // value
        except ZeroDivisionError:
            return None


a, b = (lambda a: a * 2), (lambda b: b + 5)
obj = Example()
print(obj.divide(3), obj.divide(0), a(7), b(7))
print(obj.divide.__code__ is Example.divide.__code__)
for fn in (obj.divide, a, b):
    code = fn.__code__
    print(type(code) is types.CodeType, code.co_qualname, code.co_firstlineno, code.co_varnames)
    print(list(code.co_lines()))
    print(list(code.co_positions()))
    left = code.co_lines()
    right = code.co_lines()
    print(next(left), next(right), next(left, None), len(list(right)))
    for method in (code.co_lines, code.co_positions):
        for args, kwargs in [((1,), {}), ((), {'value': 1})]:
            try:
                method(*args, **kwargs)
            except TypeError as error:
                print(str(error))
    for attr in ('co_name', 'co_code', 'co_varnames', 'unknown'):
        try:
            setattr(code, attr, 'changed')
        except AttributeError as error:
            print(str(error))
        try:
            delattr(code, attr)
        except AttributeError as error:
            print(str(error))
