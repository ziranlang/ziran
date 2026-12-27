# Covers: stdlib.decimal.DecimalTuple
# Reads: stdlib.decimal.DecimalTuple.digits stdlib.decimal.DecimalTuple.exponent stdlib.decimal.DecimalTuple.sign
import decimal as d

for item in (d.DecimalTuple(0, (1, 3, 4), -2), d.Decimal('-23.140').as_tuple(),
             d.Decimal('NaN123').as_tuple(), d.Decimal('-Infinity').as_tuple()):
    print(item.sign, item.digits, item.exponent, item.count(item.sign), item.index(item.digits))
    print(d.Decimal(item), tuple(item))
