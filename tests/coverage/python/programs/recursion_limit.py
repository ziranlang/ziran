# Covers: stdlib.sys.setrecursionlimit stdlib.sys.getrecursionlimit
import sys
from sys import setrecursionlimit as set_limit


class Index:
    def __index__(self):
        return 97


def check(fn, *args, **kwargs):
    try:
        result = fn(*args, **kwargs)
        print(result, sys.getrecursionlimit())
    except (RecursionError, TypeError, ValueError, OverflowError) as exc:
        print(type(exc).__name__, str(exc), sys.getrecursionlimit())


def descend(n):
    global last
    last = n
    if n:
        return descend(n - 1)
    return 'ok'


def adjust(n):
    if n:
        return adjust(n - 1)
    check(set_limit, 5)
    check(set_limit, 33)


original = sys.getrecursionlimit()
try:
    print(original, sys.setrecursionlimit(80), sys.getrecursionlimit())
    for value in (0, -1, 1, True, False, 2.5, '50', None, 2**31, -2**31-1, 2**100, Index()):
        check(set_limit, value)
    check(set_limit)
    check(set_limit, 1, 2)
    check(set_limit, limit=57)
    check(sys.getrecursionlimit, 1)
    check(sys.getrecursionlimit, unused=True)
    adjust(4)
    for limit in (16, 35, 64, 18):
        sys.setrecursionlimit(limit)
        try:
            descend(100)
        except RecursionError as error:
            print(str(error), last, sys.getrecursionlimit())
        print(descend(limit - 2), last)
finally:
    sys.setrecursionlimit(original)
print(sys.getrecursionlimit())


def nested(n):
    try:
        check(set_limit, 1)
        yield n
        if n:
            yield from nested(n - 1)
    finally:
        check(set_limit, 1)


first = nested(2)
second = nested(1)
print(next(first), next(second))
check(set_limit, 1)
print(list(first))
second.close()
check(set_limit, 1)
