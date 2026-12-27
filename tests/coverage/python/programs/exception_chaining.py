# Covers: Raise Try With stdlib.sys builtin.RuntimeError builtin.TypeError stdlib.sys.exception stdlib.sys.exit
import sys


def state(error):
    print(type(error).__name__, str(error),
          type(error.__context__).__name__, type(error.__cause__).__name__,
          error.__suppress_context__)


print(sys.exception() is None)
outer = ValueError('outer')
try:
    raise outer
except ValueError:
    print(sys.exception() is outer)
    for cause in [None, TypeError('cause'), KeyError]:
        try:
            raise RuntimeError('explicit') from cause
        except RuntimeError as caught:
            state(caught)
            print(caught.__context__ is outer, sys.exception() is caught)
    print(sys.exception() is outer)
    try:
        raise LookupError('implicit')
    except LookupError as caught:
        state(caught)
    try:
        1 // 0
    except ZeroDivisionError as caught:
        print(caught.__context__ is outer)
    def reraised():
        raise
    try:
        reraised()
    except ValueError as caught:
        print(caught is outer, caught.__context__ is None)
print(sys.exception() is None)
try:
    raise
except RuntimeError as caught:
    state(caught)

# Reusing an exception replaces context and breaks implicit chaining cycles.
first, second = ValueError('first'), TypeError('second')
try:
    raise first
except ValueError:
    try:
        raise second
    except TypeError:
        try:
            raise first
        except ValueError:
            print(first.__context__ is second, second.__context__ is None)

try:
    try:
        raise ValueError('finally')
    finally:
        print(str(sys.exception()))
        raise TypeError('replacement')
except TypeError as caught:
    state(caught)
print(sys.exception() is None)


def returns():
    try:
        raise ValueError('return')
    finally:
        print(str(sys.exception()))
        return 7


print(returns(), sys.exception() is None)
for i in [0, 1]:
    try:
        raise ValueError('loop')
    except ValueError:
        if i == 0:
            continue
        break
print(sys.exception() is None)


class Manager:
    def __enter__(self):
        return self

    def __exit__(self, kind, error, traceback):
        print(sys.exception() is error, kind is ValueError)
        raise TypeError('exit')


try:
    with Manager():
        raise ValueError('body')
except TypeError as caught:
    state(caught)
print(sys.exception() is None)
for value in [None, 3, (1, 2)]:
    try:
        sys.exit(value)
    except SystemExit as caught:
        print(caught.code == value, caught.args)
try:
    raise 3
except TypeError as caught:
    state(caught)
try:
    raise ValueError('bad cause') from 3
except TypeError as caught:
    state(caught)
print("exit")
sys.exit()
print("unreachable")
