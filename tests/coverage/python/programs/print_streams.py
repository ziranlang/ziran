# Covers: builtin.print stdlib.io stdlib.contextlib
# Calls: stdlib.contextlib.redirect_stdout
from contextlib import redirect_stdout
from io import StringIO

out, other=StringIO(), StringIO()
redirect=redirect_stdout(out)
with redirect as stream:
    print('root', 1, sep='→',end='')
    with redirect_stdout(other):
        print('nested')
        with redirect:
            print('reentry',file=None,end='!')
        print('next',file=other,end=None)
    print('back','again',sep=None)
    print('outside', file=other, end='')
print(stream is out, repr(out.getvalue()), repr(other.getvalue()))
try:
    with redirect:
        print('ok')
        raise ValueError('test')
except ValueError:
    print('restored',repr(out.getvalue()))
