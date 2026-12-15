"""Filter a descending sequence and materialize the selected elements."""


def select(n):
    return [i * i for i in range(n, -11, -2) if i % 7]


values = select(150000)
print(len(values), values[0], values[-1], sum(values))
