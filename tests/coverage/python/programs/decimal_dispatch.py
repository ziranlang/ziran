# Covers: stdlib.decimal.Decimal.imag stdlib.decimal.Decimal.radix stdlib.decimal.Decimal.real
# Calls: stdlib.decimal.Context.abs stdlib.decimal.Context.canonical stdlib.decimal.Context.copy_abs stdlib.decimal.Context.copy_decimal stdlib.decimal.Context.copy_negate stdlib.decimal.Context.copy_sign stdlib.decimal.Context.divide_int stdlib.decimal.Context.divmod stdlib.decimal.Context.fma stdlib.decimal.Context.is_canonical stdlib.decimal.Context.is_finite stdlib.decimal.Context.is_infinite stdlib.decimal.Context.is_nan stdlib.decimal.Context.is_normal stdlib.decimal.Context.is_qnan stdlib.decimal.Context.is_signed stdlib.decimal.Context.is_snan stdlib.decimal.Context.is_subnormal stdlib.decimal.Context.is_zero stdlib.decimal.Context.minus stdlib.decimal.Context.normalize stdlib.decimal.Context.number_class stdlib.decimal.Context.plus stdlib.decimal.Context.power stdlib.decimal.Context.radix stdlib.decimal.Context.same_quantum stdlib.decimal.Context.scaleb stdlib.decimal.Context.to_eng_string stdlib.decimal.Context.to_integral stdlib.decimal.Context.to_integral_exact stdlib.decimal.Context.to_integral_value stdlib.decimal.Context.to_sci_string
import decimal as d

c = d.Context(prec=4, Emin=-5, Emax=5)
for v in (d.Decimal('-23.075'), d.Decimal('-0.00'), d.Decimal('1e-6'), d.Decimal('1e5'), d.Decimal('Infinity'), d.Decimal('NaN')):
    print(c.is_finite(v), c.is_infinite(v), c.is_signed(v), c.is_nan(v), c.is_zero(v), c.is_snan(v), c.is_qnan(v))
    print(c.is_normal(v), c.is_subnormal(v), c.is_canonical(v), c.number_class(v))
    print(c.copy_decimal(v), c.canonical(v), c.copy_abs(v), c.copy_negate(v), c.copy_sign(v, 1))
    print(c.abs(v), c.plus(v), c.minus(v), c.normalize(v))
    print(c.to_integral(v), c.to_integral_value(v), c.to_integral_exact(v), c.to_sci_string(v), c.to_eng_string(v))
    print(c.same_quantum(v, 1), d.Decimal.real.__get__(v) is v, d.Decimal.imag.__get__(v))
print(c.radix(), d.Decimal.radix(d.Decimal(1)))
print(c.fma(10, 11, 12), c.scaleb(12, -2), c.power(12, 3))
print(c.divide_int(-41, 3), c.divmod(-41, 3))
for mode in (d.ROUND_HALF_EVEN, d.ROUND_FLOOR):
    with d.localcontext(rounding=mode, capitals=0) as context:
        context.clear_traps()
        for text in ('NaN', '-NaN12', '-sNaN3', '-0', '0', '-Infinity'):
            value = d.Decimal(text)
            print(mode, value, abs(value), +value, -value, context.abs(value), context.plus(value), context.minus(value))
        print(context.to_eng_string(d.Decimal('1E+11')), context.to_sci_string(d.Decimal('1E+11')))
