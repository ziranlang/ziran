# Covers: stdlib.sys.builtin_module_names stdlib.sys.stdlib_module_names
import sys
from sys import builtin_module_names, stdlib_module_names

print(builtin_module_names is sys.builtin_module_names,
      stdlib_module_names is sys.stdlib_module_names)
print(type(builtin_module_names).__name__, type(stdlib_module_names).__name__)
print(builtin_module_names)
print(sorted(stdlib_module_names))
print(builtin_module_names.index('sys'), builtin_module_names[-3:])
print(sorted(stdlib_module_names.intersection(('sys', 'pathlib', 'sys.path'))))
print('email' in stdlib_module_names, 'email.message' in stdlib_module_names)
print('sys' in builtin_module_names, 'pathlib' in builtin_module_names)
