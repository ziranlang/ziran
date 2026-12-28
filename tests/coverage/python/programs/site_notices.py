# Covers: builtin.copyright builtin.credits builtin.license stdlib.sys.copyright
# Stdin: "bad\n\nq\n"
import builtins
import sys
from _sitebuiltins import _Printer

print(copyright is builtins.copyright, credits is builtins.credits, license is builtins.license)
print(isinstance(license, _Printer), repr(copyright) == sys.copyright, repr(license))
print(sys.copyright, repr(credits))
copyright()
credits()
license()
