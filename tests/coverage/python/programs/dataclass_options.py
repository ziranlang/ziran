# Covers: stdlib.dataclasses
from dataclasses import dataclass, field, fields, asdict

calls = []

def create(name):
    calls.append(name)
    return len(calls)

@dataclass(kw_only=True, slots=True)
class Catalog:
    key: str = field(kw_only=False)
    a: int = field(default_factory=lambda: create('a'))
    b: int = field(init=False, default_factory=lambda: create('b'))
    c: int = field(kw_only=False, default_factory=lambda: create('c'))

one = Catalog('book')
two = Catalog('hat', a=20)
print(one, two, calls, Catalog.__match_args__, asdict(two))
print([(f.name, f.kw_only) for f in fields(one)])
try:
    one.d = 'extra'
except AttributeError:
    print('slots')
try:
    hash(one)
except TypeError:
    print('unhashable')
