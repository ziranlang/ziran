# Covers: builtin.map builtin.zip builtin.enumerate builtin.pow builtin.round builtin.sum
def show(call):
    try:
        print(repr(call()))
    except (TypeError, ValueError) as error:
        print(type(error).__name__, error)


show(lambda: list(map(lambda a, b: a + b, [1, 2, 3], [10, 20])))
show(lambda: list(map(lambda *values: values, [1, 2], "ab", (5, 6))))
show(lambda: list(map(max, [1, 5], [3, 2])))
show(lambda: list(map(str, [1, 2])))
numbers = iter([1, 2, 3, 4])
print(list(map(pow, numbers, [2, 2])), next(numbers))
show(lambda: list(zip([1, 2], [3, 4], strict=True)))
show(lambda: list(zip([1, 2], [3], strict=True)))
show(lambda: list(zip([1], [3], [4, 5], strict=True)))
show(lambda: list(zip([1, 2], [3], strict=False)))
show(lambda: list(enumerate("ab", start=5)))
show(lambda: list(enumerate("ab", -1)))
show(lambda: list(enumerate("ab", 10 ** 20)))
show(lambda: list(enumerate("ab", 0.5)))
show(lambda: sum(["a"], ""))
show(lambda: [pow(3, 4, 5), pow(3, -1, 7), pow(-3, 3, 7), pow(3, 4, -5), pow(2, exp=5)])
show(lambda: pow(2, -1, 4))
show(lambda: pow(2, 3, 0))
show(lambda: [round(2.675, 2), round(1.005, 2), round(0.125, 2), round(0.375, 2), round(-0.04, 1), round(1234, -2)])
