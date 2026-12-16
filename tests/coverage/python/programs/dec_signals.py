# Covers: stdlib.decimal stdlib._pydecimal
import decimal, _pydecimal

for mod in (decimal, _pydecimal):
    D = mod.Decimal
    with mod.localcontext() as c:
        for operation in [lambda: D('bad'), lambda: D('1') / D('0'), lambda: D('0') / D('0'), lambda: D('NaN') < D(1), lambda: D('Infinity') - D('Infinity')]:
            c.clear_flags()
            try:
                operation()
            except mod.DecimalException as e:
                print(type(e).__name__, c.flags[mod.DivisionByZero], c.flags[mod.InvalidOperation])
        c.clear_traps()
        c.clear_flags()
        print(D('-1')/D('0'), D(0)/D(0), D('bad'), D('sNaN11') + D(2), D('NaN') > D(3))
        print(c.flags[mod.DivisionByZero], c.flags[mod.InvalidOperation])
        print(D(1)/3, c.flags[mod.Inexact], c.flags[mod.Rounded])
