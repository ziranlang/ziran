"""Consume a filtered generator without retaining the individual results."""


def total(n):
    return sum((i + 3) % 31 for i in range(n) if i % 5)


print(total(90000))
