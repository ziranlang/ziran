# Covers: stdlib.array.array stdlib.warnings
import warnings
from array import array

with warnings.catch_warnings(record=True) as seen:
    warnings.simplefilter('always')
    for i in range(3):
        value = array('u', 'xy🦆')
        value.insert(2, 'a')
        value.fromlist(['b'])
        print(value[::-1], value * 2, value + value)
    array('w', '字')
    for item in seen:
        print(item.category.__name__, str(item.message), item.filename, item.lineno, item.line)
with warnings.catch_warnings(record=True) as seen:
    warnings.simplefilter('default')
    for i in range(4):
        array('u')
    print(len(seen))
with warnings.catch_warnings(action='error'):
    try:
        array('u')
    except DeprecationWarning as exc:
        print(str(exc))
for i in range(4):
    print(array('u', 'hello'))
