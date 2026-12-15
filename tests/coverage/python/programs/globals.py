# Covers: Global Name Call builtin.globals builtin.locals builtin.vars builtin.dir builtin.id
def set_value(n):
    global value
    value = n
set_value(5)
print(value)

namespace = globals()
later = 8
print(namespace['later'], namespace['namespace'] is namespace)
del later
try:
    print(namespace['later'])
except KeyError:
    print('removed')
print(namespace is locals(), namespace is vars(), namespace['__name__'])
set_value(6)
print(namespace['value'])
namespace['value'] = 12
print(value)


def inspect_names(first, second):
    amount = first + second
    before = locals()
    print(before, dir())
    amount += 1
    print(before['amount'], vars()['amount'], globals()['value'])
    print(id(before) == id(before), id(before) != id(locals()))


inspect_names(3, 6)
