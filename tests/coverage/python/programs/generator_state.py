# Covers: stdlib.types.GeneratorType
# Reads: stdlib.types.GeneratorType.gi_running stdlib.types.GeneratorType.gi_suspended stdlib.types.GeneratorType.gi_yieldfrom
import types


def state(g):
    print(type(g) is types.GeneratorType, g.gi_running, g.gi_suspended,
          None if g.gi_yieldfrom is None else type(g.gi_yieldfrom).__name__)


def child():
    state(g)
    state(sub)
    try:
        value = yield 1
        state(sub)
        yield value
    except ValueError:
        state(sub)
        yield 9
    finally:
        state(sub)
    return 15


def parent():
    state(g)
    try:
        result = yield from sub
        state(g)
        yield result
        yield from [10, 20]
    finally:
        state(g)


sub = child()
g = parent()
state(g)
state(sub)
print(next(g))
state(g)
state(sub)
print(g.gi_yieldfrom is sub, g.send(7))
state(g)
print(g.throw(ValueError()))
state(sub)
print(next(g))
state(g)
state(sub)
print(next(g))
state(g)
print(next(g.gi_yieldfrom))
print(next(g, 'done'))
state(g)
sub = child()
g = parent()
print(next(g))
g.close()
state(g)
state(sub)
x = (v for v in (2, 3))
state(x)
print(next(x))
state(x)
print(list(x))
state(x)


def reentrant():
    try:
        next(g)
    except ValueError as error:
        print(str(error), g.gi_running, g.gi_suspended)
    yield 4
    raise RuntimeError('end')


g = reentrant()
for key in ('gi_running', 'gi_suspended', 'gi_yieldfrom', 'other'):
    for fn, args in ((setattr, (key, 1)), (delattr, (key,))):
        try:
            fn(g, *args)
        except AttributeError as error:
            print(str(error))
try:
    g.send(3)
except TypeError as error:
    print(str(error), g.gi_running, g.gi_suspended)
print(next(g))
try:
    next(g)
except RuntimeError as error:
    print(str(error))
state(g)
