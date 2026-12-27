# Covers: builtin.slice builtin.property
# Calls: builtin.property.deleter builtin.property.getter builtin.property.setter builtin.slice.indices

def get(item):
    return item.data


def set_value(item, value):
    item.data = value + 1


def remove(item):
    del item.data


field = property()
readable = field.getter(get)
writable = readable.setter(set_value)
full = writable.deleter(remove)
print(field.fget, readable.fset, writable.fdel)
print(full.fget is get, full.fset is set_value, full.fdel is remove)


class Item:
    number = full


item = Item()
item.number = 3
print(item.number)
del item.number
print(hasattr(item, 'data'))
for span in (slice(3), slice(None, None, -1), slice(-20, 18, 3)):
    print(span.indices(7))
