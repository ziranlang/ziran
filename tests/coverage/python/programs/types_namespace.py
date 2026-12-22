# Covers: stdlib.types
from types import SimpleNamespace
from copy import replace

obj = SimpleNamespace({'name': 'alpha', 'tags': []}, name='beta')
obj.age = 4
print(type(obj), obj, obj.__dict__)
other = replace(obj, name='gamma')
other.tags.append('ok')
print(obj, other, obj == other, SimpleNamespace(**obj.__dict__) == obj)
del obj.age
obj.__dict__['name'] = 'delta'
print(obj.name, obj, hasattr(obj, 'age'))
obj.child = obj
print(obj)

live = SimpleNamespace(a=1, b=2, c=3)
fields = live.__dict__
fields['d'] = 4
print(live.d, live)
live.a = 10
print(fields['a'], fields.pop('b'), hasattr(live, 'b'), fields.setdefault('e', 5), live.e)
fields.update(a=11, f=6)
print(live.a, live.f, fields.popitem(), hasattr(live, 'f'))
del fields['c']
print(hasattr(live, 'c'), getattr(live, 'c', 'missing'), list(fields))
fields.clear()
print(live, hasattr(live, 'a'), live == SimpleNamespace())
fields[1] = 'number'
setattr(live, 'z', None)
print(live.z, len(fields), fields is live.__dict__)
try:
    del live.absent
except AttributeError as error:
    print(type(error).__name__)
