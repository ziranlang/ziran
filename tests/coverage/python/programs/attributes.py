# Covers: builtin.super builtin.getattr builtin.setattr builtin.delattr builtin.hasattr builtin.callable builtin.AttributeError
class Counter:
    def value(self):
        return 4

class Double(Counter):
    def value(self):
        return 2 * super().value()

counter = Double()
setattr(counter, 'amount', counter.value())
print(getattr(counter, 'amount'), hasattr(counter, 'amount'), callable(counter.value))
delattr(counter, 'amount')
print(getattr(counter, 'amount', None))
try:
    getattr(counter, 'amount')
except AttributeError:
    print('deleted')

from dataclasses import FrozenInstanceError as MissingAttribute

missing = MissingAttribute('descriptor missing')
failure = ValueError('descriptor failure')

class Descriptors:
    def __init__(self):
        self.reads = 0

    @property
    def value(self):
        self.reads += 1
        return self.reads

    @property
    def absent(self):
        raise missing

    @property
    def broken(self):
        raise failure

descriptors = Descriptors()
print(getattr(descriptors, 'value'), descriptors.reads)
print(hasattr(descriptors, 'value'), descriptors.reads)
print(hasattr(descriptors, 'absent'))
print(getattr(descriptors, 'absent', 'default'))
print(getattr(descriptors, 'absent', None))
try:
    getattr(descriptors, 'absent')
except MissingAttribute as error:
    print(error is missing, str(error))
try:
    hasattr(descriptors, 'broken')
except ValueError as error:
    print(error is failure, str(error))
try:
    getattr(descriptors, 'broken', 'default')
except ValueError as error:
    print(error is failure, str(error))
try:
    hasattr(descriptors, 1)
except TypeError:
    print('attribute name type')
