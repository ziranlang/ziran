# Covers: stdlib.contextlib Yield With
from contextlib import contextmanager


@contextmanager
def managed(label):
    print('enter', label)
    try:
        yield label + '!'
    except ValueError as e:
        print('caught', str(e))
    finally:
        print('exit', label)


with managed('normal') as value:
    print(value)
with managed('recover'):
    raise ValueError('test')
try:
    with managed('propagate'):
        raise IndexError('bad')
except IndexError:
    print('propagated')


@contextmanager
def log(label):
    print('enter', label)
    try:
        yield
    finally:
        print('exit', label)


@log('function')
def test(value):
    return value + 1


print(test(1), test(2))
