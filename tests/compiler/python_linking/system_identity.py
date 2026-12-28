import importlib
import sys
from sys import modules

print(modules['sys'] is sys, sys.modules is modules)
print(importlib.import_module('sys') is sys, __import__('sys') is sys)
print(importlib.import_module('sys').path is sys.path)
