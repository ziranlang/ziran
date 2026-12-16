# Covers: stdlib._collections_abc
from _collections_abc import Iterator, Iterable, Generator

class Steps(Iterator):
    def __init__(self):
        self.i = 0

    def __next__(self):
        if self.i == 3:
            raise StopIteration
        self.i += 1
        return self.i

it = Steps()
print(iter(it) is it, next(it), list(it), next(it, 9))

def items():
    yield 3
    yield 4

for it in [items(), (n for n in range(2)), iter([1]), filter(None, [0, 1]), map(str, [1])]:
    print(isinstance(it, Iterable), isinstance(it, Iterator), isinstance(it, Generator), list(it))
