# Covers: FunctionDef Return Call Global Nonlocal Lambda Starred builtin.map builtin.list builtin.range builtin.sum
calls = 0
def counter(start=0):
    n = start
    def add(x, *, factor=2):
        global calls
        nonlocal n
        n += x * factor
        calls += 1
        return n
    return add
f = counter(3)
print(f(2), f(*[4], factor=3), calls)
print(list(map(lambda x: x * x, range(4))))
def total(first, *rest, **options):
    return first + sum(rest) + options['extra']
print(total(1, 2, 3, extra=4))
