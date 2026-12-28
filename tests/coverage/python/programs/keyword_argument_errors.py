# Covers: Call

def pair(first, second):
    return first, second


class Sample:
    def accept(self, *, size=0):
        return size


def outer():
    def nested(value, **extras):
        return value, sorted(extras.items())
    return nested


def ordered(left, right, /, optional=0):
    return left, right, optional


for attempt in (
    lambda: pair(1, 2, extra=3),
    lambda: pair(1, missing=2),
    lambda: pair(1, 2, first=3),
    lambda: pair(1, 2, **{'odd-key': 3}),
    lambda: pair(1, 2, unexpected=3, another=4),
    lambda: Sample().accept(width=4),
    lambda: outer()(1, value=2),
    lambda: ordered(1, 2, left=3),
    lambda: ordered(right=1, left=2),
    lambda: ordered(1, 2, missing=3),
    lambda: (lambda: None)(bad=3),
):
    try:
        attempt()
    except TypeError as error:
        print(str(error))
print(pair(1, second=2), ordered(1, 2, optional=3), outer()(1, valid=2))
