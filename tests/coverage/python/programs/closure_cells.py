# Covers: stdlib.types.CellType
# Reads: stdlib.types.CellType.cell_contents
import types


def make(value):
    label = 'first'

    def read():
        return value, label

    def update(new):
        nonlocal value
        value = new

    def nested():
        return lambda: value

    return read, update, nested()


read, update, again = make(2)
label, cell = read.__closure__
print(make.__closure__, type(cell) is types.CellType, read.__code__.co_freevars)
print(cell is update.__closure__[0], cell is again.__closure__[0])
print(cell is make(2)[1].__closure__[0], read(), cell.cell_contents)
update(7)
print(cell.cell_contents, again())
cell.cell_contents = [5]
label.cell_contents = 'second'
print(read(), cell.cell_contents is again())
del cell.cell_contents
try:
    print(cell.cell_contents)
except ValueError as error:
    print(str(error))
try:
    print(again())
except NameError as error:
    print(type(error).__name__, str(error))
update(None)
print(read(), cell.cell_contents)

empty = types.CellType()
full = types.CellType(3)
print(type(empty).__name__, empty == types.CellType(), empty < full, full >= types.CellType(3))
for attr in ('cell_contents', 'cell_contents'):
    delattr(full, attr)
print(empty == full)
setattr(empty, 'cell_contents', 7)
print(empty.cell_contents, empty > full, empty == types.CellType(7))
for fn, args, kwargs in ((types.CellType, (2, 3), {}), (types.CellType, (), {'value': 1}),
                         (hash, (empty,), {}), (setattr, (empty, 'other', 7), {})):
    try:
        print(fn(*args, **kwargs))
    except Exception as error:
        print(type(error).__name__, str(error))

field = types.CellType.cell_contents
print(field.__get__(empty), field.__set__(empty, 9), empty.cell_contents, field.__delete__(empty))
for target in (empty, 2):
    try:
        print(field.__get__(target))
    except (ValueError, TypeError) as error:
        print(type(error).__name__, str(error))
print(hasattr(full, '__dict__'))
for fn, args in ((delattr, (full, 'other')), (setattr, (read, '__closure__', None)),
                 (delattr, (read, '__closure__'))):
    try:
        fn(*args)
    except AttributeError as error:
        print(str(error))


class Box:
    def owner(self):
        return __class__


print(Box.owner.__closure__[0].cell_contents is Box)
items = [lambda: i for i in (1, 2)]
shared = items[0].__closure__[0]
print(shared is items[1].__closure__[0], shared.cell_contents)
shared.cell_contents = 8
print(items[1]())
del shared.cell_contents
try:
    print(items[0]())
except NameError as error:
    print(str(error))
