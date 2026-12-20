"""Range consumers must agree with CPython without fused guard selectors."""


def consume(a, b, step):
    r = range(a, b, step)
    print(list(range(a, b, step)), sum(range(a, b, step)), len(r), bool(r))
    print(list(r), sum(r, 19), sum(r, 10**35), r.start, r.stop, r.step)
    if r:
        print(r[0], r[-1])


for start in (-9, 0, 12):
    for stop in (-10, 0, 9):
        for stride in (-6, -1, 1, 4):
            consume(start, stop, stride)


limit = 9007199254740991
huge = 10**40
consume(-limit, limit, 6004799503160660)
consume(limit, -limit, -6004799503160660)
consume(limit - 8, limit, 3)
consume(-limit + 8, -limit, -3)
consume(huge, huge + 10, 3)
consume(-huge, -huge - 10, -3)
consume(-huge, huge, huge - 1)
consume(True, 6, True)
print(list(range(3, **{})))
print([i for i in range(huge, huge + 3)])
for i in range(-huge, -huge + 3):
    print(i)
print(sum(i for i in range(huge, huge + 3)))
print(list(range(5)), sum(range(5)), list(range(3, 6)), sum(range(3, 6)))
print(sum(range(3), 0.5), sum(range(0), True))
print(sum(range(100000)), sum(range(100000, -100001, -1)))
print(sum(range(limit - 4, limit), -4 * limit))
print(sum(range(huge, huge + 4), -4 * huge))
long_range = range(-limit, limit)
print(len(long_range), long_range[limit], long_range[-1])
very_long = range(huge)
print(bool(very_long), very_long[huge - 1], very_long[-2])


events = []


class Bound:
    def __init__(self, value):
        self.value = value
        events.append(('make', value))

    def __index__(self):
        events.append(('index', self.value))
        if self.value == 42:
            raise RuntimeError('index')
        return self.value


print(list(range(Bound(7), Bound(-3), Bound(-2))))
print(sum(range(Bound(7), Bound(-3), Bound(-2))))
print(events)
for attempt in (lambda: list(range(Bound(0), Bound(42), Bound(1))),
                lambda: sum(range(Bound(0), Bound(4), Bound(0))),
                lambda: list(range(Bound(1.5))), lambda: sum(range(3.0)),
                lambda: range(stop=3), lambda: range(), lambda: range(1, 2, 3, 4),
                lambda: range(2)[2], lambda: range(2)[-3],
                lambda: len(very_long), lambda: list(very_long)):
    try:
        print(attempt())
    except (IndexError, OverflowError, RuntimeError, TypeError, ValueError) as error:
        print(type(error).__name__)
print(events)


class Start:
    def __add__(self, value):
        events.append(('add', value))
        return self


initial = Start()
print(sum(range(3), initial) is initial, events)
make_range, collect, total = range, list, sum
bounds = (8, 1, -3)
print(collect(make_range(*bounds)), total(make_range(*bounds)))
values = make_range(4)
first = collect(values)
first[0] = 99
print(first, collect(values), total(values))


def shadow(range, list, sum):
    print(list(range(8)), sum(range(9)))


shadow(lambda n: [n, n], lambda x: x[0], lambda x: x[-1])
