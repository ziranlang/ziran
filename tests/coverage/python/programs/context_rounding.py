# Covers: stdlib.decimal
# Calls: stdlib.decimal.Context.copy stdlib.decimal.Context.create_decimal_from_float stdlib.decimal.Context.quantize stdlib.decimal.Context.remainder stdlib.decimal.Context.subtract
import decimal as d

c = d.Context(prec=4)
copy = c.copy()
copy.prec = 6
for value in (0.1, -3.25, 1.125, 2.5):
    x = c.create_decimal_from_float(value)
    print(x, copy.create_decimal_from_float(value))
    print(c.quantize(x, d.Decimal('0.1')), c.subtract(3, x), c.remainder(10, x))
print(copy.prec, c.prec, copy is c, copy.flags is c.flags, copy.traps is c.traps)
