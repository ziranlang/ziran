# Covers: builtin.property
"""Exercise explicit descriptor calls independently of normal attribute access."""

class Holder:
    def __init__(self, x):
        self.x = x
    @property
    def value(self):
        return self.x * 2
    @value.setter
    def value(self, arg):
        self.x = arg
        return self.x
obj = Holder(4)
print(Holder.value.__get__(obj), Holder.value.__set__(obj, 11), obj.value)
print(Holder.value.__get__(None, Holder) is Holder.value)
for p in (property(), property(lambda x: x)):
    try:
        p.__set__(obj, 5)
    except AttributeError as e:
        print(str(e))
try:
    property().__get__(obj)
except AttributeError as e:
    print(str(e))
try:
    Holder.value.__delete__(obj)
except AttributeError as error:
    print(str(error))
try:
    Holder.value.__get__(None, None)
except TypeError as error:
    print(str(error))

def clear(target):
    target.x = 0
    return 1

print(Holder.value.deleter(clear).__delete__(obj), obj.x)
