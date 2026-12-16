# Covers: stdlib.decimal
from decimal import Context, Decimal, localcontext

for p in [0, -1, 1.2, '10']:
    try:
        Context(prec=p)
    except (TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
with localcontext() as ctx:
    for key, bad in [('rounding', 'floor'), ('prec', 0), ('Emax', -1), ('Emin', 1), ('capitals', 2), ('clamp', 2)]:
        try:
            setattr(ctx, key, bad)
        except (TypeError, ValueError) as error:
            print(type(error).__name__, getattr(ctx, key))
try:
    Decimal(1).s = True
except AttributeError as error:
    print(str(error))
