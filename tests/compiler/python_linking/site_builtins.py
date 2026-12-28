"""The imported builtins module is live. A wildcard import takes a snapshot."""
import importlib
import sys
from builtins import *

module = importlib.import_module('builtins')
print(module is __import__('builtins'), module is sys.modules['builtins'])
print(quit is module.quit, license is module.license, repr(credits), repr(copyright))
module.quit = None
print(quit is module.quit, repr(quit))
del quit
print(quit is None)
del module.quit
try:
    print(quit)
except NameError as error:
    print(type(error).__name__)
