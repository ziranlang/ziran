# Covers: builtin.quit builtin.exit
import builtins
import sys
from _sitebuiltins import Quitter

for leave in (quit, exit):
    print(isinstance(leave, Quitter), leave is getattr(builtins, leave.name), repr(leave))
    for args in ((), (None,), (0,), ('later',), ((1, 2),)):
        try:
            leave(*args)
        except SystemExit as error:
            print(error.args, error.code, sys.stdin.closed)
    try:
        leave(code=4)
    except SystemExit as error:
        print(error.code)
