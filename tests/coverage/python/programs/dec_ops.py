# Covers: stdlib.decimal stdlib._pydecimal
# Calls: stdlib.decimal.Decimal.adjusted stdlib.decimal.Decimal.fma stdlib.decimal.Decimal.normalize stdlib.decimal.Decimal.scaleb
import decimal, _pydecimal

for module in (decimal, _pydecimal):
    D = module.Decimal
    for a, b in [('7.0500', '-2.3'), ('-7.0500', '2.3'), ('-0.00', '5.00'), ('1E+2', '4'), ('1234567890123456789.99', '11.02'), ('1', '7')]:
        x, y = D(a), D(b)
        print(x + y, x - y, x * y, x / y, x // y, x % y, divmod(x, y))
        print(x < y, x == y, x > y, y <= x, x != y, 3 >= x, x < 3)
        print(x + 1, 1 - x, 2 * x, x / 2, x ** 2, y ** -2, +x, -x, abs(x))
        print(y.fma(x, D('0.3456')), x.normalize(), x.adjusted(), x.scaleb(2))
    print(sum([D('0.1'), D('0.2')]), D(1) / 8, D('1.00') / D('2.0'))
