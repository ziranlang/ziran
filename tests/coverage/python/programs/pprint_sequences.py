# Covers: stdlib.pprint
# Calls: stdlib.pprint.PrettyPrinter.pformat
from pprint import PrettyPrinter, pformat

items = [0, 1, 2, 3, (4, 5), (6,), 7, [8, 9, 10], 11, 12]
for width in [8, 15, 18, 32]:
    printer = PrettyPrinter(width=width, compact=True)
    print(repr(printer.pformat(items)))
print(repr(pformat([[1, 2], [3, 4], [5, 6]], width=6, indent=2)))
print(repr(pformat((('hello',),), width=5)))
print(repr(pformat({'red', 'green', 'blue'}, width=12)))
print(pformat([1, [2, [3]], (), {'x': 7}], depth=1))
print(pformat([1, [2, [3]], (), {'x': 7}], depth=2))
