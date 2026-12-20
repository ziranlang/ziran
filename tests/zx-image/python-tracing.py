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

# Repeated sites must preserve Python policy in compatibility calls, including
# values that the old numeric truth shortcut handled as JavaScript values.
for _ in range(513):
    assert bool(float('nan'))
    assert not bool(0.0)
    assert bool(float('inf'))
    assert -7 // 3 == -3 and -7 % 3 == 2
    assert (2 ** 53 - 1) + 2 == 9007199254740993
    assert ((2 ** 53 - 1) + 2) - 2 == 9007199254740991
    assert 1 << 70 == 1180591620717411303424
    assert -9 >> 2 == -3
print('numeric policy')

class Hooks:
    def __init__(self):
        self.events = []
    def __bool__(self):
        self.events.append('bool')
        return True
    def __add__(self, other):
        self.events.append(other)
        return self
    def append(self, item):
        self.events.append(item)
        return 73

hooks = Hooks()
for i in range(513):
    assert bool(hooks)
    assert hooks + i is hooks
    assert hooks.append(i) == 73
assert len(hooks.events) == 1539
print('hooks', hooks.events[:6], hooks.events[-3:])
for values in ([3, -7, 5], [], [2 ** 53 - 1, 2, -2]):
    print(sum(values), sum(values, 4))
left = [[1]]
for _ in range(513):
    repeated = left * 3
    joined = left + left
    assert repeated[0] is left[0] and repeated[2] is left[0]
    assert joined[0] is joined[1]
print('list identity')
