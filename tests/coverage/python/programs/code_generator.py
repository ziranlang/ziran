# Covers: stdlib.types.GeneratorType
# Reads: stdlib.types.GeneratorType.gi_code
import sys
import types


def counter(start):
    print(sys._getframe().f_code is counter.__code__)
    yield start
    yield start + 1


def show(g):
    print(type(g) is types.GeneratorType, g.gi_code is counter.__code__)
    print(g.gi_code.co_name, g.gi_code.co_flags, g.gi_code.co_varnames)


g = counter(4)
show(g)
print(next(g))
show(g)
print(list(g))
show(g)
