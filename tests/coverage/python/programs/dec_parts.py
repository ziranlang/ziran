# Covers: stdlib.decimal stdlib._decimal stdlib._pydecimal
# Calls: stdlib.decimal.Decimal.as_tuple stdlib.decimal.Decimal.copy_abs stdlib.decimal.Decimal.copy_negate stdlib.decimal.Decimal.copy_sign stdlib.decimal.Decimal.is_finite stdlib.decimal.Decimal.is_infinite stdlib.decimal.Decimal.is_nan stdlib.decimal.Decimal.is_qnan stdlib.decimal.Decimal.is_signed stdlib.decimal.Decimal.is_snan stdlib.decimal.Decimal.is_zero
import decimal, _decimal, _pydecimal

print(decimal.Decimal is _decimal.Decimal, decimal.Decimal is _pydecimal.Decimal)
for module in (decimal, _decimal, _pydecimal):
    D = module.Decimal
    for text in ('-0.00', '1.230000', '1E+4', '0E-9', '0.000001', '1.234E-7', ' -1_2.٣٠ ', '+Infinity', '-NaN003', 'sNaN2', '123456789012345678901234567890'):
        x = D(text)
        t = x.as_tuple()
        print(x, repr(x), t, t.sign, t.digits, t.exponent, D(t))
        print(x.is_signed(), x.is_finite(), x.is_zero(), x.is_infinite(), x.is_nan(), x.is_qnan(), x.is_snan())
        print(x.copy_abs(), x.copy_negate(), x.copy_sign(D('-0')))
    print(D((1, (0, 1, 2, 0), -2)), D(True), D(10**40+7))
