# Covers: stdlib.decimal.Decimal
# Calls: stdlib.decimal.Decimal.canonical stdlib.decimal.Decimal.is_canonical stdlib.decimal.Decimal.to_integral stdlib.decimal.Decimal.to_integral_exact
import decimal as d

for value in (d.Decimal('-1.75'), d.Decimal(0), d.Decimal('Infinity'), d.Decimal('-0.1250')):
    print(value, value.is_canonical(), value.canonical() is value)
    with d.localcontext() as context:
        context.clear_flags()
        print(value.to_integral(), context.flags[d.Inexact], context.flags[d.Rounded])
        print(value.to_integral_exact(), context.flags[d.Inexact], context.flags[d.Rounded])
