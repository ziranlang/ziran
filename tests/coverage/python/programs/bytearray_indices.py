# Covers: builtin.bytearray builtin.IndexError builtin.ValueError builtin.TypeError builtin.OverflowError
class Index:
    def __init__(self, number):
        self.number = number

    def __index__(self):
        return self.number


class Clear:
    def __index__(self):
        data.clear()
        return 0


for key in (True, False, Index(1), Index(-2), Index(256), Index('x'), 1.0, None,
            'x', [], 10**25, Index(10**25), Clear()):
    data = bytearray(b'abc')
    try:
        print(data[key])
        data[key] = 88
        print(bytes(data))
        del data[key]
        print(bytes(data))
    except (IndexError, TypeError) as error:
        print(type(error).__name__, str(error), bytes(data))
    data = bytearray(b'abc')
    try:
        data[1] = key
        print(bytes(data), bytes(bytearray([key])))
    except (IndexError, ValueError, TypeError) as error:
        print(type(error).__name__, str(error), bytes(data))
    try:
        print(len(bytearray(key)))
    except (TypeError, ValueError, OverflowError) as error:
        print(type(error).__name__, str(error))
