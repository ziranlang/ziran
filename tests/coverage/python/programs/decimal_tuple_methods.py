# Covers: stdlib.decimal.DecimalTuple.count stdlib.decimal.DecimalTuple.index
import decimal

for text in ('0', '1.20', '-0.1', 'NaN23', 'Infinity'):
    parts = decimal.Decimal(text).as_tuple()
    print(parts, decimal.DecimalTuple.count(parts, 0), decimal.DecimalTuple.index(parts, parts.digits))
    try:
        decimal.DecimalTuple.index(parts, 12)
    except ValueError as error:
        print(str(error))
for method in (decimal.DecimalTuple.count, decimal.DecimalTuple.index):
    print(method((2, 3, 2), 2))
    for args in ((), (None,), ([], 2), (parts,), (parts, 1, 2, 3, 4)):
        try:
            method(*args)
        except TypeError as error:
            print(str(error))
