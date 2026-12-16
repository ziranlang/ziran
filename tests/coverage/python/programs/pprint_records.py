# Covers: stdlib.pprint stdlib.dataclasses stdlib.types
from dataclasses import dataclass, field
from types import SimpleNamespace
from pprint import PrettyPrinter, pformat

@dataclass
class Ticket:
    title: str
    codes: list[int]
    secret: str = field(default='x', repr=False)

for obj in [Ticket('project kickoff', [1, 2, 3]), SimpleNamespace(hello=1, items=[2,3,4])]:
    print(repr(pformat(obj, width=21)))
    print(repr(pformat([obj, obj], width=34)))
    print(repr(pformat(obj, width=90)))

p = PrettyPrinter()
row = [1, 2, 3]
text, readable, recursive = p.format({'row': row}, {id(row): 1}, None, 0)
print('Recursion on list' in text, str(id(row)) in text, readable, recursive)
