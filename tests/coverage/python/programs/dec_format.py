# Covers: stdlib.decimal stdlib.decimal.ROUND_UP
from decimal import Decimal, localcontext, ROUND_UP, Inexact, Rounded

for text in ('1.25', '19.995', '-0', '-0.0000567', '123456.70', '1E-7', '1.200E+7', 'NaN', '-Infinity'):
    x = Decimal(text)
    print(f'{x} {x:>12.2f} {x:+.1%} {x:,.3f} {x:.2e} {x:.1E} {x:.4g}')
    print(format(x, 'f'), format(x, 'z.2f'), format(x, '*^14.3f'))
with localcontext(prec=2, rounding=ROUND_UP) as c:
    c.clear_flags()
    print(format(Decimal('12345.024'), '.2f'), c.flags[Inexact], c.flags[Rounded])
