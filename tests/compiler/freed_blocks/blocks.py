from .memory import used

COUNT = 50000


def fill():
    def block():
        items = []
        for i in range(COUNT):
            items.append([i])

    block()
    return used()


def clear():
    items = []
    for i in range(COUNT):
        items.append([i])
    items = None
    return used()


class Holder:
    pass


def branch():
    holder = Holder()
    holder.items, count = [[i] for i in range(COUNT)], 0
    holder.items = None
    items = None
    if COUNT:
        items = []
        for i in range(COUNT):
            items.append([i])
    del items
    return used()


before = used()
print("fill", str(fill() < before + 1000).lower())
print("clear", str(clear() < before + 1000).lower())
print("branch", str(branch() < before + 1000).lower())
items = []
for i in range(COUNT):
    items.append([i])
items = None
print("file", str(used() < before + 1000).lower())
