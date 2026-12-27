# Covers: stdlib.sys.displayhook stdlib.sys.warnoptions
import builtins
import contextlib
import io
import sys
from sys import warnoptions

print(warnoptions is sys.warnoptions, sys.warnoptions)
sys.warnoptions.append('error')
print(warnoptions.pop(), sys.warnoptions)


class Display:
    def __repr__(self):
        return 'cleared' if builtins._ is None else 'recursive'


value = Display()
stream = io.StringIO()
with contextlib.redirect_stdout(stream):
    sys.displayhook('café')
    prior = builtins._
    sys.displayhook(None)
    unchanged = builtins._ is prior
    result = sys.displayhook(value)
print(prior, unchanged, result, builtins._ is value, repr(stream.getvalue()))
sys.displayhook([None, False, 'Δ'])
print(builtins._)
