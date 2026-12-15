"""Update a two-dimensional position and accumulate its squared distance."""


class Position:
    def __init__(self):
        self.x = 3
        self.y = 4

    def shift(self, distance):
        self.x += distance
        self.y -= distance

    def rise(self, distance):
        self.y += distance

    def squared_distance(self):
        return self.x * self.x + self.y * self.y


def walk(steps):
    position = Position()
    total = 0
    for i in range(steps):
        position.shift(i % 3)
        position.rise(i % 5)
        total += position.squared_distance()
    print(total, position.x, position.y)


walk(65000)
