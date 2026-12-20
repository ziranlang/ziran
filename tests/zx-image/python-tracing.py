"""Exercise binding and indexing repeatedly at the same saved-image call sites."""


def fixed(a, b=7):
    return 10 * a + b


def variadic(a, /, *values, scale=2, **options):
    return a + sum(values) * scale + options.get('extra', 0)


def apply(fn, count):
    total = 0
    for i in range(count):
        total += fn(i)
    return total


class Counter:
    def __init__(self, value):
        self.value = value

    def step(self, amount, scale=1):
        self.value += amount * scale
        return self.value


first = Counter(3)
second = Counter(11)
detached = first.step
for fn in (fixed, variadic, detached, second.step, detached):
    print(apply(fn, 513), first.value, second.value)
print(first.step(2, 3), detached(4, scale=5), second.step(amount=6))
print(fixed(2), fixed(2, 0), fixed(b=1, a=3), fixed(2, **{}))
print(variadic(2, 3, 4, scale=5, extra=6), variadic(1, *[2, 3], **{'extra': 7}))
for invoke in (lambda: fixed(), lambda: fixed(1, a=2), lambda: fixed(1, 2, 3),
               lambda: fixed(1, unknown=0), lambda: variadic(a=1)):
    try:
        invoke()
    except TypeError:
        print('TypeError')
    else:
        raise AssertionError('invalid binding accepted')


def update(values, index):
    total = 0
    for i in range(513):
        values[index] = values[index] + 1
        total += values[index] + [i, i + 1][-1]
    return total


items = [3, 5, 7]
for key in (1, -1, -3, 0):
    print(update(items, key), items)
for key in (-4, 3):
    try:
        print(items[key])
    except IndexError:
        print('read IndexError')
    try:
        items[key] = 0
    except IndexError:
        print('write IndexError')
print(items)
texts = ['a😀b', '\ud800\udc00', '😀', '']
print([len(texts[i]) for i in range(-4, 4)])
