# Covers: stdlib.decimal stdlib._decimal
# Calls: stdlib.decimal.Decimal.quantize stdlib.decimal.Decimal.to_integral_value
from decimal import Decimal as D, localcontext, getcontext
from _decimal import ROUND_05UP, ROUND_CEILING, ROUND_FLOOR, ROUND_UP, ROUND_DOWN, ROUND_HALF_EVEN, ROUND_HALF_UP, ROUND_HALF_DOWN

for mode in [ROUND_05UP, ROUND_CEILING, ROUND_FLOOR, ROUND_UP, ROUND_DOWN, ROUND_HALF_EVEN, ROUND_HALF_UP, ROUND_HALF_DOWN]:
    with localcontext(prec=4, rounding=mode) as ctx:
        print(mode, ctx.prec, getcontext() is ctx, D(1)/3, D(-10)/6, +D('999.99'))
        for s in ['2.500', '-3.500', '-0.505', '0.125', '-0.115', '2.551']:
            x = D(s)
            print(x.quantize(D('.01')), x.quantize(D('1'), rounding=ROUND_HALF_EVEN), x.to_integral_value(), round(x), round(x, 2), round(x, -1))
print(getcontext().prec, getcontext().rounding)
