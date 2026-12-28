import importlib

# A literal dynamic import must link the system module on its own.
first = importlib.import_module('sys')
print(first.__name__, first.modules['sys'] is first, first.version_info[:2])
print(__import__('sys') is first)
