# Covers: stdlib.reprlib
from reprlib import *

class Token:
    def __repr__(self):
        return 'unabridged'

class Custom(Repr):
    def repr_Token(self, x, level):
        return 'token-' + str(level)

    def repr_int(self, x, level):
        return '<' + super().repr_int(x, level) + '>'

r = Custom(maxlevel=3, maxlong=7)
print(r.repr([1, Token(), [1234567890, Token()]]))
print(r.repr({'z': 1, 4: 0, 'b': 3}))
print(Repr.repr(r, (2, Token())))

class Fault:
    def __repr__(self):
        raise ValueError('bad repr')

bad = Fault()
print(r.repr(bad) == '<Fault instance at ' + hex(id(bad)) + '>')

class Retry:
    active = False

    @recursive_repr()
    def __repr__(self):
        if not self.active:
            self.active = True
            raise ValueError('first call')
        return 'retried ' + self.__repr__()

obj = Retry()
try:
    obj.__repr__()
except ValueError as exc:
    print(str(exc))
print(obj.__repr__())
