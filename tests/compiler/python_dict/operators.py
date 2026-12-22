"""Integer, float and index operators at the edges of their direct paths."""
import itertools

BIG = 2 ** 31
numbers = [0, 1, -1, 7, -7, 65535, BIG - 1, BIG, -BIG, -BIG - 1, 2 ** 53 - 1, 2 ** 53, 2 ** 70,
           -(2 ** 70), 0.0, -0.0, 2.0, 1.5, -2.5, 1e16, float("inf"), float("nan")]


class Value:
    def __init__(self, n):
        self.n = n

    def __add__(self, other):
        return ("add", self.n, other)

    def __radd__(self, other):
        return ("radd", self.n, other)

    def __mod__(self, other):
        return ("mod", self.n, other)

    def __eq__(self, other):
        return 5

    def __index__(self):
        return self.n


def assigned(a, b):
    x = [a, a, a]
    x[0] += b
    x[1] -= b
    x[2] *= b
    return x


def show(work):
    try:
        value = work()
        print(repr(value), type(value).__name__)
    except (ArithmeticError, IndexError, TypeError) as error:
        print(type(error).__name__, error if isinstance(error, IndexError) else "")


for a, b in itertools.product(numbers, numbers):
    for work in (lambda: a + b, lambda: a - b, lambda: a * b, lambda: a < b, lambda: a > b,
                 lambda: a <= b, lambda: a >= b, lambda: a == b, lambda: a != b,
                 lambda: assigned(a, b)):
        show(work)
for a, b in itertools.product([0, 1, 7, 65535, BIG - 1, BIG], [1, 2, 7, 31, BIG]):
    for work in (lambda: a % b, lambda: -a % b, lambda: a // b, lambda: -a // b, lambda: a & b,
                 lambda: a ^ b, lambda: a >> b, lambda: -a >> b, lambda: a / b):
        show(work)
show(lambda: 1 // 0)
show(lambda: 1 % 0)
v = Value(1)
print(v + 1, 1 + v, v % 3, bool(v == 1), [4, 5, 6][v], "abc"[v])
print("a" == "a", "a" != "b", "a" == 1, 1 < 2 < 3, 1 < 3 < 2, 3 > 2 >= 2 == 2)
four = len("four")
x, y = 1 / four, 1 / four
print(x is y, x == y)

items, pair, data = [1, 2], (1, 2), b"ab"


def put(at):
    items[at] = 0


def remove(at):
    del items[at]


for at in (0, -1, True, 2, -3, 2 ** 40, 0.0, 1.5, "a", None):
    for work in (lambda: items[at], lambda: pair[at], lambda: data[at], lambda: "ab"[at]):
        try:
            print(work())
        except (IndexError, TypeError) as error:
            print(type(error).__name__, str(error)[:40])
for work in (lambda: put(5), lambda: remove(5), lambda: items.pop(5), lambda: [].pop()):
    show(work)
print(len(items), len([]), items.pop(), items[-1])
