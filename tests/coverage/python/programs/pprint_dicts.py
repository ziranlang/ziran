# Covers: stdlib.pprint
from pprint import pformat, saferepr

data = {'z': [4, 5, 6], 'alpha': {'b': 'text', 'a': (1,)}, 'total': 1234567}
print(saferepr(data))
for width in [15, 24, 45, 128]:
    print(repr(pformat(data, indent=2, width=width, underscore_numbers=True)))
    print(repr(pformat(data, width=width, sort_dicts=False)))
print(pformat({3: 5, 'z': 0, 1: 4, 'a': 2}))
