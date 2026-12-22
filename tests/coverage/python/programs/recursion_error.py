# Covers: builtin.RecursionError Try With
def deep(n):
    return 1 + deep(n + 1)


for kind in (RecursionError, RuntimeError, Exception, ValueError):
    try:
        try:
            deep(0)
        except kind as error:
            print(kind.__name__, type(error).__name__, isinstance(error, RuntimeError))
    except BaseException as error:
        print('not', kind.__name__, type(error).__name__)


class Suppress:
    def __enter__(self):
        return self

    def __exit__(self, kind, error, trace):
        print('exit', kind is RecursionError)
        return True


with Suppress():
    deep(0)


def finish(n):
    try:
        return finish(n + 1)
    finally:
        pass


try:
    finish(0)
except RecursionError as error:
    print('finally', type(error).__name__)
print('alive')
