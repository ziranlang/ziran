# Covers: builtin.classmethod builtin.staticmethod builtin.property
class Scale:
    factor = 2

    @staticmethod
    def shift(value, offset=1):
        return value + offset

    @classmethod
    def compute(cls, value):
        return cls.shift(value) * cls.factor

    @classmethod
    def label(cls):
        return cls.__name__

class Triple(Scale):
    factor = 3

print(Scale.shift(4), Triple().shift(4, 2))
print(Scale.compute(4), Triple.compute(4), Triple().compute(4))
print(Scale.label(), Triple.label(), Triple().label())

class Meter:
    def __init__(self, value):
        self.value = value

    @property
    def doubled(self):
        return 2 * self.value

    @doubled.setter
    def doubled(self, value):
        self.value = value // 2

    @property
    def readonly(self):
        return self.value + 1

meter = Meter(5)
print(meter.doubled, meter.readonly)
meter.doubled = 18
print(meter.doubled, meter.value)
try:
    meter.readonly = 0
except AttributeError:
    print('read only')
