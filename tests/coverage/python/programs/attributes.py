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
