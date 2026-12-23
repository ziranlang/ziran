def depth(n):
    if n == 0:
        raise ValueError("bottom")
    return depth(n - 1)


class Box:
    def __init__(self, items):
        self.items = items

    def get(self, i):
        return self.items[i]


box = Box([1, 2, 3])
total = 0
for i in range(3):
    total += box.get(i)
print(total)
try:
    depth(3)
except ValueError as error:
    print("caught", error)
print(
    box.get(7))
