# Covers: stdlib.reprlib
from reprlib import Repr

r = Repr(indent=2, maxdict=1, maxlist=2)
print(r.repr({'a': [(1,), [], 3], 'b': 4}).replace('\n', '|'))
r.indent = '--'
print(r.repr(({'z': [1, 2, 3]},)).replace('\n', '|'))
r.indent = 0
print(r.repr([1, (2,)]).replace('\n', '|'))
r.indent = -2
try:
    r.repr([1])
except ValueError as exc:
    print(type(exc).__name__, str(exc))
