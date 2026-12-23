"""Functions, methods and classes tell their names."""

import functools


def plain(a, b=2):
    return a


class A:
    def method(self):
        return 1

    @staticmethod
    def fixed():
        return 2

    @classmethod
    def made(cls):
        return 3

    @property
    def value(self):
        return 4


def outer():
    def inner():
        return 1

    return inner


def log(f):
    @functools.wraps(f)
    def wrapped(*a):
        return f(*a)

    return wrapped


@log
def decorated():
    return 5


async def later():
    pass


def gen():
    yield 1


def delete():
    pass


print(plain.__name__, plain.__qualname__)
print(A.method.__name__, A().method.__name__, A.method.__qualname__)
print(A.fixed.__name__, A.made.__name__, A.fixed.__qualname__)
print(outer().__name__, outer().__qualname__)
print(decorated.__name__, (lambda: 1).__name__, later.__name__, gen.__name__, delete.__name__)
print(A.__name__, len.__name__, print.__name__, [].append.__name__)
plain.__name__ = "other"
print(plain.__name__)
print(getattr(plain, "__name__"), hasattr(plain, "__name__"), hasattr(3, "__name__"))
class Outer:
    def deep(self):
        def local():
            pass

        return local

    key = lambda self: 1


print(Outer.__qualname__, Outer().deep().__qualname__, Outer.key.__name__, Outer.key.__qualname__)
f = functools.partial(plain, 1)
print(hasattr(f, "__name__"), f(2))
print(A, repr(A.fixed).startswith("<class"), int.__name__, sorted.__qualname__)
print([g.__name__ for g in (plain, gen, later)], sorted([outer, gen], key=lambda g: g.__name__)[0].__name__)
