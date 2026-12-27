# Covers: stdlib.decimal.Decimal
# Calls: stdlib.decimal.DecimalTuple.count stdlib.decimal.DecimalTuple.index
import decimal

for text in ('0', '1.20', '-0.1', 'NaN23', 'Infinity'):
    parts = decimal.Decimal(text).as_tuple()
    print(parts, parts.count(0), parts.index(parts.digits))
    try:
        parts.index(12)
    except ValueError as error:
        print(str(error))
