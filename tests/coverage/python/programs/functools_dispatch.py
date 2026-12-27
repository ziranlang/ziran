# Covers: stdlib.functools.singledispatch stdlib.functools.singledispatchmethod
# Calls: stdlib.functools.singledispatchmethod.register
import functools

@functools.singledispatch
def label(value):
    return 'base'

@label.register(int)
def numeric(value):
    return 'integer'

@label.register(float)
def floating(value):
    return 'float'

print([label(x) for x in (1, True, 1.5, 1.0, 'text', [], None)])
print(label.dispatch(bool) is numeric, label.dispatch(float) is floating)
class Show:
    def default(self, value):
        return 'object', value

    show = functools.singledispatchmethod(default)

    @show.register(str)
    def text(self, value):
        return 'string', value.upper()

obj = Show()
print(obj.show(42), obj.show('hi'))
