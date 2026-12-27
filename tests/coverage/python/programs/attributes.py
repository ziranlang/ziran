# Covers: builtin.super builtin.getattr builtin.setattr builtin.delattr builtin.hasattr builtin.callable builtin.AttributeError stdlib.dataclasses.FrozenInstanceError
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

for mutation in range(6):
    try:
        if mutation == 0:
            setattr(descriptors, 'value', 7)
        elif mutation == 1:
            delattr(descriptors, 'value')
        elif mutation == 2:
            descriptors.value = 7
        elif mutation == 3:
            del descriptors.value
        elif mutation == 4:
            object.__setattr__(descriptors, 'value', 7)
        else:
            object.__delattr__(descriptors, 'value')
    except AttributeError as error:
        print(type(error).__name__, str(error))
print('mutation did not read', descriptors.reads)
print('property retained', descriptors.value)

class InheritedDescriptors(Descriptors):
    pass

inherited = InheritedDescriptors()
try:
    delattr(inherited, 'value')
except AttributeError as error:
    print('inherited', str(error), inherited.reads)

mutation_failure = TypeError('mutation failure')

class MutationHooks:
    def __setattr__(self, name, value):
        raise mutation_failure

    def __delattr__(self, name):
        raise mutation_failure

hooks = MutationHooks()
try:
    setattr(hooks, 'value', 7)
except TypeError as error:
    print('setter identity', error is mutation_failure)
try:
    delattr(hooks, 'value')
except TypeError as error:
    print('deleter identity', error is mutation_failure)
object.__setattr__(hooks, 'ordinary', 7)
print('object setter bypasses hook', hooks.ordinary)
object.__delattr__(hooks, 'ordinary')
print('object deleter bypasses hook', hasattr(hooks, 'ordinary'))

class WritableProperty:
    def __init__(self):
        self.stored = 0

    @property
    def value(self):
        return self.stored

    @value.setter
    def value(self, value):
        if value < 0:
            raise mutation_failure
        self.stored = value

writable = WritableProperty()
setattr(writable, 'value', 7)
print('property setter', writable.value)
try:
    setattr(writable, 'value', -1)
except TypeError as error:
    print('property setter identity', error is mutation_failure)
