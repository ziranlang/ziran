# Covers: stdlib.dataclasses stdlib.dataclasses.Field
# Calls: stdlib.dataclasses.make_dataclass
from dataclasses import make_dataclass, field, fields, Field, asdict

Row = make_dataclass('Row', ['key', ('count', int, field(default=2))],
                     namespace={'cost': lambda self, price: price * self.count})
Special = make_dataclass('Special', [('code', str, 'X')], bases=(Row,), module='records')
a = Row('a')
b = Special('b', count=4)
print(a, b, a.cost(7), b.cost(5), asdict(b))
print(Row.__name__, Row.__module__, Special.__module__)
print([(f.name, f.type, isinstance(f, Field)) for f in fields(Special)])
try:
    make_dataclass('Bad', ['key', 'key'])
except TypeError as e:
    print(str(e))
try:
    make_dataclass('Bad', ['class'])
except TypeError as e:
    print(str(e))
