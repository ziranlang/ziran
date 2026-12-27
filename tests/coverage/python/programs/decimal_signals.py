# Covers: stdlib.decimal.Clamped.add_note stdlib.decimal.Clamped.args stdlib.decimal.Clamped.with_traceback stdlib.decimal.DecimalException stdlib.decimal.DecimalException.add_note stdlib.decimal.DecimalException.args stdlib.decimal.DecimalException.with_traceback stdlib.decimal.DivisionByZero stdlib.decimal.DivisionByZero.add_note stdlib.decimal.DivisionByZero.args stdlib.decimal.DivisionByZero.with_traceback stdlib.decimal.FloatOperation stdlib.decimal.FloatOperation.add_note stdlib.decimal.FloatOperation.args stdlib.decimal.FloatOperation.with_traceback stdlib.decimal.Inexact.add_note stdlib.decimal.Inexact.args stdlib.decimal.Inexact.with_traceback stdlib.decimal.InvalidOperation.add_note stdlib.decimal.InvalidOperation.args stdlib.decimal.InvalidOperation.with_traceback stdlib.decimal.Overflow.add_note stdlib.decimal.Overflow.args stdlib.decimal.Overflow.with_traceback stdlib.decimal.Rounded.add_note stdlib.decimal.Rounded.args stdlib.decimal.Rounded.with_traceback stdlib.decimal.Subnormal.add_note stdlib.decimal.Subnormal.args stdlib.decimal.Subnormal.with_traceback stdlib.decimal.Underflow.add_note stdlib.decimal.Underflow.args stdlib.decimal.Underflow.with_traceback
import decimal


def check(error, arguments, add_note, with_traceback):
    print(type(error).__name__, arguments.__get__(error))
    print(add_note(error, 'source'), add_note(error, 'context'), error.__notes__)
    try:
        raise error
    except BaseException as caught:
        print(caught is error, with_traceback(caught, None) is error, caught.__traceback__)


check(decimal.DecimalException('failure'), decimal.DecimalException.args,
      decimal.DecimalException.add_note, decimal.DecimalException.with_traceback)
check(decimal.Clamped('failure'), decimal.Clamped.args,
      decimal.Clamped.add_note, decimal.Clamped.with_traceback)
check(decimal.DivisionByZero('failure'), decimal.DivisionByZero.args,
      decimal.DivisionByZero.add_note, decimal.DivisionByZero.with_traceback)
check(decimal.FloatOperation('failure'), decimal.FloatOperation.args,
      decimal.FloatOperation.add_note, decimal.FloatOperation.with_traceback)
check(decimal.Overflow('failure'), decimal.Overflow.args,
      decimal.Overflow.add_note, decimal.Overflow.with_traceback)
check(decimal.Subnormal('failure'), decimal.Subnormal.args,
      decimal.Subnormal.add_note, decimal.Subnormal.with_traceback)
check(decimal.Inexact('failure'), decimal.Inexact.args,
      decimal.Inexact.add_note, decimal.Inexact.with_traceback)
check(decimal.InvalidOperation('failure'), decimal.InvalidOperation.args,
      decimal.InvalidOperation.add_note, decimal.InvalidOperation.with_traceback)
check(decimal.Rounded('failure'), decimal.Rounded.args,
      decimal.Rounded.add_note, decimal.Rounded.with_traceback)
check(decimal.Underflow('failure'), decimal.Underflow.args,
      decimal.Underflow.add_note, decimal.Underflow.with_traceback)
