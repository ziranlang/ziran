# Covers: stdlib.decimal stdlib._decimal stdlib.decimal.ROUND_FLOOR stdlib.decimal.ROUND_HALF_UP
# Calls: stdlib.decimal.Context stdlib.decimal.Context.Etiny stdlib.decimal.Context.Etop stdlib.decimal.Context.add stdlib.decimal.Context.create_decimal stdlib.decimal.Context.divide stdlib.decimal.Context.multiply stdlib.decimal.Decimal stdlib.decimal.Decimal.is_normal stdlib.decimal.Decimal.is_subnormal stdlib.decimal.Decimal.number_class stdlib.decimal.Decimal.same_quantum stdlib.decimal.Decimal.to_eng_string stdlib.decimal.getcontext stdlib.decimal.localcontext stdlib.decimal.setcontext
from decimal import Decimal, Context, localcontext, ROUND_HALF_UP, ROUND_FLOOR, getcontext, setcontext
import _decimal

outer = getcontext()
c = Context(prec=5, rounding=ROUND_HALF_UP, Emin=-5, Emax=6)
setcontext(c)
print(getcontext() is c, _decimal.getcontext() is c, c.Etiny(), c.Etop())
print(c.add(1, Decimal('0.00005')), c.multiply(Decimal('1.2555'), 10), c.divide(2, 3))
for text in ['12.34567', '12300', '1E-7', '1.0000012E-3', '0.00000123', '2E+5', '0E+8', '0.00']:
    a = c.create_decimal(text)
    print(a, a.to_eng_string(), a.is_normal(), a.is_subnormal(), a.number_class(), a.same_quantum(Decimal('0.01')))
with localcontext(c, prec=2) as first:
    with localcontext(rounding=ROUND_FLOOR) as second:
        print(first is second, Decimal('9.99') + Decimal('0.001'), Decimal(-1) / 6)
    print(Decimal(-1) / 6, getcontext() is first)
print(getcontext() is c, c.prec, c.rounding)
setcontext(outer)
print(getcontext().prec)
