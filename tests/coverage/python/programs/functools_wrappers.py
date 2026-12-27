# Covers: stdlib.functools.WRAPPER_ASSIGNMENTS stdlib.functools.WRAPPER_UPDATES stdlib.functools.update_wrapper stdlib.functools.wraps stdlib.functools.cached_property
import functools

print(functools.WRAPPER_ASSIGNMENTS, functools.WRAPPER_UPDATES)
def original(x):
    return x + 2
original.tag = 'wrapped'

def first(x):
    return original(x) * 3
print(functools.update_wrapper(first, original) is first, first(2), first.__name__, first.tag, first.__wrapped__ is original)

@functools.wraps(original, assigned=('tag',), updated=())
def second(x):
    return original(x) - 1
print(second(8), second.__name__, second.tag, second.__wrapped__ is original)

class Sample:
    def __init__(self):
        self.count = 0

    @functools.cached_property
    def value(self):
        self.count += 1
        return self.count * 10

obj = Sample()
print(obj.value, obj.value, obj.count)
obj.value = 99
print(obj.value, obj.count)
del obj.value
print(obj.value, obj.count)
