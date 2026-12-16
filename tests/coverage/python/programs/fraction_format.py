# Covers: stdlib.fractions
from fractions import Fraction as F

for value in (F(22, 7), F(-1, 8), F(10), F(1, 30000), F(10001, 10000)):
    print(f'{value:.2f}', f'{value:+.3e}', f'{value:.4g}', f'{value:.1%}')
    print(format(value, '#'), format(value, '*>12,'), format(value, 'z.0f'))
for spec in ('05', 'd', '>.1', '.g'):
    try:
        print(format(F(3, 7), spec))
    except ValueError as exc:
        print(str(exc))
