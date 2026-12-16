# Covers: stdlib._typing TypeAlias
from _typing import TypeAliasType

calls = []

def resolve():
    calls.append(1)
    if len(calls) == 1:
        raise LookupError('early')
    return str

type Text = resolve()
try:
    print(Text.__value__)
except LookupError:
    print('delayed')
print(isinstance(Text, TypeAliasType), Text.__value__, Text.__value__, len(calls))

type Choice[T: (str, int) = str] = list[T]
t = Choice.__type_params__[0]
print(t.__constraints__, t.__bound__, t.__default__, t.has_default(), t.__infer_variance__)
