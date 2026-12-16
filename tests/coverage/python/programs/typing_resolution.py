# Covers: stdlib.typing TypeAlias
from typing import get_args

T = 'surrounding'

def capture[T](value: T = T, *, label=T):
    return value, label, T is capture.__type_params__[0]

print(capture(), capture('hello', label='x'))
type Pending[T: Later = Later] = dict[Later, T]
param = Pending.__type_params__[0]
for obj, attr in ((Pending, '__value__'), (param, '__bound__'), (param, '__default__')):
    try:
        getattr(obj, attr)
    except NameError as error:
        print(str(error))

class Later:
    pass

print(get_args(Pending.__value__)[0] is Later, param.__bound__ is Later, param.__default__ is Later)
type Missing = list[UndefinedName]
try:
    print(Missing.__value__)
except NameError as error:
    print(str(error))
