# Covers: stdlib.decimal stdlib.decimal.Clamped stdlib.decimal.Inexact stdlib.decimal.Overflow stdlib.decimal.Rounded stdlib.decimal.Subnormal stdlib.decimal.Underflow
# Calls: stdlib.decimal.Context.clear_flags stdlib.decimal.Context.clear_traps
from decimal import Decimal as D, localcontext, Overflow, Underflow, Inexact, Subnormal, Rounded, Clamped

with localcontext(prec=3, Emin=-3, Emax=3) as c:
    c.clear_traps()
    for text in ('9999', '-9.995E+3', '1E-4', '-0.00001234', '0.0000009', '1000', '-0E-20'):
        c.clear_flags()
        x = c.create_decimal(text)
        print(x, x.number_class(), [c.flags[k] for k in [Overflow, Underflow, Inexact, Subnormal, Rounded, Clamped]])
    print(D(2) / D('Infinity'), D('-Infinity') * D(0), D('Infinity') + 4, D('-Infinity') < -10)
    for text in ('NaN', '-Infinity', 'Infinity'):
        try:
            print(D(text).as_integer_ratio())
        except (ValueError, OverflowError) as e:
            print(type(e).__name__, str(e))
