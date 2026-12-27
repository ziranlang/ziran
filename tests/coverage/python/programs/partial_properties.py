# Covers: stdlib.functools.partial
# Reads: stdlib.functools.partial.args stdlib.functools.partial.func stdlib.functools.partial.keywords
from functools import partial

def describe(*args, **kw):
    return args, sorted(kw.items())

base = partial(describe, 1, key='original')
child = partial(base, 2, key='new', option=3)
for bound in (base, child):
    print(bound.func is describe, bound.args, sorted(bound.keywords.items()))
    print(bound(4, key='call'))
child.keywords['key'] = 'changed'
print(base(), child())
