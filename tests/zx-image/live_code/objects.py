# Objects, exceptions and generators in busy loops.
class Shape:
    def __init__(self, width, height):
        self.width = width
        self.height = height

    def area(self):
        return self.width * self.height


class Square(Shape):
    def __init__(self, side):
        super().__init__(side, side)


total = 0
for i in range(200):
    total += (Square(i) if i % 2 else Shape(i, 2)).area()
print(total)


def check(n):
    if n % 7 == 3:
        raise ValueError(n)
    return n // 2


failed = 0
for i in range(100):
    try:
        failed += check(i)
    except ValueError as error:
        failed -= error.args[0]
print(failed)


def countdown(n):
    while n:
        yield n
        n -= 1


print(sum(countdown(100)), sorted({i * 37 % 11 for i in range(50)}))
