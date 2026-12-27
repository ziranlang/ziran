# Covers: stdlib.inspect
import inspect


def square(x):
    return x * x


class Record:
    @property
    def value(self):
        return 7


for obj in (square, Record, Record(), 42, None):
    print(inspect.isfunction(obj), inspect.isclass(obj), inspect.ismodule(obj),
          inspect.isdatadescriptor(obj))
print(inspect.ismodule(inspect), inspect.isdatadescriptor(Record.value))


class Impostor:
    __code__ = 'text'
    __name__ = 'model'
    __spec__ = None
    __mro__ = ()
    __bases__ = ()


for obj in (Impostor(), lambda: 3, len, inspect, int):
    print(inspect.isfunction(obj), inspect.ismodule(obj), inspect.isclass(obj))
