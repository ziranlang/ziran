# Covers: Yield Try With stdlib.contextlib
from contextlib import contextmanager

@contextmanager
def context(label):
    try:
        yield label
    except ValueError as error:
        print('context caught', label, str(error))
    finally:
        print('context finally', label)

def values():
    for label in ('first', 'second'):
        try:
            yield label
            raise ValueError(label)
        except ValueError as outer:
            try:
                yield str(outer)
                raise KeyError('inner')
            except KeyError as inner:
                print('nested', str(inner), str(outer))
            yield str(outer)
        finally:
            print('finally', label)
    try:
        yield 'sequential'
        raise IndexError('last')
    except IndexError as error:
        yield str(error)
    with context('one') as one, context('two') as two:
        yield one + two
        raise ValueError('handled')
    with context('three'):
        yield 'done'

print(list(values()))
