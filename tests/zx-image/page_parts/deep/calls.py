# Calls without end stop with an error, whatever lies between them.
def plain(n):
    return 1 + plain(n + 1)


def finished(n):
    try:
        return 1 + finished(n + 1)
    finally:
        pass


def caught(n):
    try:
        raise ValueError(n)
    except ValueError:
        return caught(n + 1)


def keyed(n):
    return sorted([2, 1], key=lambda x: keyed(n + 1))


class Box:
    def __repr__(self):
        return "<" + repr(Box()) + ">"


for call in (plain, finished, caught, keyed, lambda n: repr(Box()), finished):
    try:
        call(0)
    except RecursionError as error:
        print(call.__name__, type(error).__name__)
print("alive")
