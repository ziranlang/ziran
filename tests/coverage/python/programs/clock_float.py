# Covers: builtin.float stdlib.math
from math import isinf, isnan

for text in ['inf', ' +InFiniTy ', '-INF', 'nan', '-NaN', '+NAN', '1_2.5', '٣.٢٥', '-.4e-1', '25.e-1']:
    v = float(text)
    print(isinf(v), isnan(v), v < 0, v)
for text in ['', '  ', '1_.0', '0x10', '1e', 'nan1', '1__2', 'infinite']:
    try:
        print(float(text))
    except ValueError as e:
        print(str(e))
