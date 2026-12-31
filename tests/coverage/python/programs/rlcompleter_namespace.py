# Covers: stdlib.rlcompleter
from rlcompleter import Completer


class Base:
    def check(self, value):
        return value


class Example(Base):
    _hidden = 2

    def clear(self):
        pass

    @property
    def choice(self):
        raise AssertionError('completion ran a property')


def zebra():
    pass


def zero(value):
    return value


names = {'zebra': zebra, 'zero': zero, 'len': 2, 'obj': Example()}
names['obj'].child = Example()
completer = Completer(names)
for prefix in ('ze', 'len', 'finally', 'continue', 'match', 'obj.c', 'obj._h',
               'obj.child.ch', 'absent.c', 'obj().c'):
    print(prefix, [completer.complete(prefix, i) for i in range(4)])
print(completer.complete('ze', 0))
del names['zero']
print(completer.complete('ze', 1), completer.complete('ze', 0), completer.complete('ze', 1))
try:
    Completer(['invalid'])
except TypeError as error:
    print(str(error))
print(Completer().complete('zebr', 0), completer.complete('prin', 0))
names['text'] = 'word'
for prefix in ('text.up', 'text.strip', 'str.up', 'objec'):
    print(completer.complete(prefix, 0))
