# Covers: stdlib.decimal.InvalidOperation stdlib.decimal.ROUND_05UP stdlib.decimal.ROUND_CEILING stdlib.decimal.ROUND_DOWN stdlib.decimal.ROUND_HALF_DOWN stdlib.decimal.ROUND_HALF_EVEN
# Reads: stdlib.decimal.Context.Emax stdlib.decimal.Context.Emin stdlib.decimal.Context.capitals stdlib.decimal.Context.clamp stdlib.decimal.Context.prec stdlib.decimal.Context.rounding
import decimal as d

for mode in (d.ROUND_05UP, d.ROUND_CEILING, d.ROUND_DOWN, d.ROUND_HALF_DOWN, d.ROUND_HALF_EVEN):
    c = d.Context(prec=3, rounding=mode, Emin=-5, Emax=5, capitals=0, clamp=1)
    print(c.prec, c.rounding, c.Emin, c.Emax, c.clamp, c.capitals)
    print(c.create_decimal('1.005'), c.create_decimal('-2.555'), c.create_decimal('1.055'))
    print(c.flags[d.Inexact], c.flags[d.Rounded], c.traps[d.InvalidOperation])
