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
