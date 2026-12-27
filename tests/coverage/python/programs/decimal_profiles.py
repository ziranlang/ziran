# Covers: stdlib.decimal.BasicContext stdlib.decimal.ConversionSyntax stdlib.decimal.ConversionSyntax.add_note stdlib.decimal.ConversionSyntax.args stdlib.decimal.ConversionSyntax.with_traceback stdlib.decimal.DefaultContext stdlib.decimal.DivisionImpossible stdlib.decimal.DivisionImpossible.add_note stdlib.decimal.DivisionImpossible.args stdlib.decimal.DivisionImpossible.with_traceback stdlib.decimal.DivisionUndefined stdlib.decimal.DivisionUndefined.add_note stdlib.decimal.DivisionUndefined.args stdlib.decimal.DivisionUndefined.with_traceback stdlib.decimal.ExtendedContext stdlib.decimal.InvalidContext stdlib.decimal.InvalidContext.add_note stdlib.decimal.InvalidContext.args stdlib.decimal.InvalidContext.with_traceback
import decimal as d

for sample in (d.DefaultContext, d.BasicContext, d.ExtendedContext):
    ctx = sample.copy()
    print(ctx.prec, ctx.rounding, ctx.Emin, ctx.Emax, ctx.capitals, ctx.clamp)
    print(sorted(k.__name__ for k, value in ctx.traps.items() if value))
    print(ctx.create_decimal('1.234567885'), sample.flags[d.Inexact], ctx.flags[d.Inexact])
    try:
        print(ctx.divide(1, 0))
    except d.DivisionByZero:
        print('division by zero trapped')


def check(error, arguments, note, traceback):
    print(type(error).__name__, isinstance(error, d.InvalidOperation), arguments.__get__(error))
    print(note(error, 'context'), error.__notes__, traceback(error, None) is error)


check(d.ConversionSyntax('input'), d.ConversionSyntax.args,
      d.ConversionSyntax.add_note, d.ConversionSyntax.with_traceback)
check(d.InvalidContext('settings'), d.InvalidContext.args,
      d.InvalidContext.add_note, d.InvalidContext.with_traceback)
check(d.DivisionImpossible('precision'), d.DivisionImpossible.args,
      d.DivisionImpossible.add_note, d.DivisionImpossible.with_traceback)
check(d.DivisionUndefined('zero'), d.DivisionUndefined.args,
      d.DivisionUndefined.add_note, d.DivisionUndefined.with_traceback)
