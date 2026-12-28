# Covers: stdlib.decimal.MAX_PREC stdlib.decimal.MAX_EMAX stdlib.decimal.MIN_EMIN stdlib.decimal.MIN_ETINY
import decimal as d
from decimal import MAX_PREC, MAX_EMAX, MIN_EMIN, MIN_ETINY

print(d.MAX_PREC, d.MAX_EMAX, d.MIN_EMIN, d.MIN_ETINY)
print(MIN_ETINY == MIN_EMIN - (MAX_PREC - 1))
for prec, lower, upper in [(MAX_PREC, MIN_EMIN, MAX_EMAX),
                           (MAX_PREC - 1, -100, 100),
                           (1, MIN_EMIN, MAX_EMAX)]:
    ctx = d.Context(prec=prec, Emin=lower, Emax=upper)
    print(ctx.prec, ctx.Emin, ctx.Emax, ctx.Etiny(), ctx.Etop())
    print(ctx.copy().Etiny() == lower - prec + 1, ctx.Etop() == upper - prec + 1)
    print(ctx.add(1, 2), ctx.multiply(11, 2))
with d.localcontext(prec=MAX_PREC, Emin=MIN_EMIN, Emax=MAX_EMAX) as ctx:
    print(d.getcontext() is ctx, ctx.Etiny() == MIN_ETINY, ctx.Etop())
    for name, value in [('prec', MAX_PREC + 1), ('Emin', MIN_EMIN - 1), ('Emax', MAX_EMAX + 1)]:
        try:
            setattr(ctx, name, value)
        except ValueError as error:
            print(type(error).__name__, str(error), getattr(ctx, name))
print(d.getcontext().prec, d.getcontext().Emin, d.getcontext().Emax)
