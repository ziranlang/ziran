# Covers: stdlib.decimal.Decimal stdlib.decimal.Context
# Calls: stdlib.decimal.Context.compare stdlib.decimal.Context.compare_signal stdlib.decimal.Context.compare_total stdlib.decimal.Context.compare_total_mag stdlib.decimal.Context.max stdlib.decimal.Context.max_mag stdlib.decimal.Context.min stdlib.decimal.Context.min_mag stdlib.decimal.Decimal.compare stdlib.decimal.Decimal.compare_signal stdlib.decimal.Decimal.compare_total stdlib.decimal.Decimal.compare_total_mag stdlib.decimal.Decimal.max stdlib.decimal.Decimal.max_mag stdlib.decimal.Decimal.min stdlib.decimal.Decimal.min_mag
import decimal

c = decimal.Context(prec=4, traps=[])
for first, second in [('0', '-0.00'), ('1.000', '1'), ('-1', '-1.0'), ('9E-50', '1E-51'),
                      ('0', 'Infinity'), ('-Infinity', '-Infinity'), ('1.99999', '-1.99999'),
                      ('NaN42', '5'), ('NaN', '-NaN99'), ('sNaN12', 'NaN1'),
                      ('-NaN4', '-sNaN15'), ('-sNaN1', '-sNaN2'), ('NaN7', 'NaN12')]:
    x = decimal.Decimal(first)
    y = decimal.Decimal(second)
    c.clear_flags()
    print(x, y, x.compare_total(y), x.compare_total_mag(y), c.compare_total(x, y), c.compare_total_mag(x, y), c.flags[decimal.InvalidOperation])
    print(x.compare(y, c), c.compare(x, y), c.flags[decimal.InvalidOperation])
    print(x.compare_signal(y, c), c.compare_signal(x, y), c.flags[decimal.InvalidOperation])
    print(x.max(y, c), x.min(y, c), x.max_mag(y, c), x.min_mag(y, c))
    print(c.max(x, y), c.min(x, y), c.max_mag(x, y), c.min_mag(x, y))
print(c.compare(9, 9), c.compare(-1, 2), c.compare_total_mag(-2, 1))
try:
    decimal.Decimal('NaN').compare_signal(1)
except decimal.InvalidOperation as error:
    print(type(error).__name__)
