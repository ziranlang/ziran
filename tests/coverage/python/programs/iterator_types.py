# Covers: builtin.iter builtin.type builtin.bytearray builtin.bytes builtin.isinstance
for value in [[1], (1,), 'abc', 'é', b'a', bytearray(b'a'), {'a': 1}, {1}, range(1)]:
    first, second = iter(value), iter(value)
    print(type(first).__name__, type(first) is type(second),
          isinstance(first, type(second)), iter(first) is first,
          list(first) == list(second))

ByteArray = bytearray


class BytearrayImpostor:
    def __iter__(self):
        return iter([1, 2])


BytearrayImpostor.__name__ = 'bytearray'
fake = BytearrayImpostor()
print(type(fake).__name__)
print(type(iter(fake)) is type(iter([])))
print(type(iter(fake)) is type(iter(ByteArray())))
for value in [ByteArray(), bytes()]:
    print(type(iter(value)).__name__)


def generate():
    yield 1


first, second = generate(), generate()
print(type(first).__name__, type(first) is type(second), iter(first) is first)
