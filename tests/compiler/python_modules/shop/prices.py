print('prices starts as', __name__)
TABLE = {'tea': 2, 'cake': 3}
calls = 0


def total(names):
    global calls
    calls += 1
    return sum(TABLE[name] for name in names)


class Price:
    def __init__(self, amount):
        self.amount = amount

    def __eq__(self, other):
        return self.amount == other.amount if isinstance(other, Price) else NotImplemented

    def __repr__(self):
        return f'Price({self.amount})'
