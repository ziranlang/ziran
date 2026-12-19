"""Bound call identity, callbacks and allocations survive warm loop sites."""
class Cell:
    def __init__(self, value):
        self.value = value
    def step(self, value):
        self.value += value
        return self.value

class Other:
    def __init__(self, value):
        self.value = value
    def step(self, value):
        self.value -= value
        return self.value

def walk(cell, count):
    total = 0
    for i in range(count):
        total += cell.step(i % 5)
    return total

first = Cell(7)
second = Other(13)
print(walk(first, 18000), first.value)
print(walk(second, 18000), second.value)
print(walk(first, 18000), first.value)

def apply(fn, count):
    total = 0
    for i in range(count):
        total += fn(i)
    return total

def plus(value):
    return value + 3

def minus(value):
    return value - 5

print(apply(plus, 18000), apply(minus, 18000), apply(plus, 18000))
# Allocate well beyond initial heap capacity while a captured object stays live.
retained = Cell(37)
for i in range(25000):
    temporary = Cell(i)
print(retained.value, temporary.value)

# The kernels compile asynchronously while the batches above run.
# Identical repeats after publication give the compiled entries their
# workload without sleeps, forced compilation or unrelated warm-ups,
# the same solution the replay case documents.
for repeat in range(16):
    print(walk(first, 18000), first.value)
    if repeat % 2:
        print(apply(plus, 18000), apply(minus, 18000), apply(plus, 18000))
