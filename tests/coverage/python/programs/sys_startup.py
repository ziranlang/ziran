# Covers: stdlib.sys.flags stdlib.sys.abiflags stdlib.sys.api_version stdlib.sys.platlibdir stdlib.sys.dont_write_bytecode stdlib.sys.pycache_prefix
import sys
from sys import flags

print(repr(sys.abiflags), sys.api_version, sys.platlibdir)
print(sys.dont_write_bytecode, sys.pycache_prefix)
print(type(flags).__module__, type(flags).__name__, isinstance(flags, tuple))
print(flags is sys.flags, repr(flags), str(flags))
print(flags.n_fields, flags.n_sequence_fields, flags.n_unnamed_fields)
print(tuple(flags), flags[2:8], flags[-1], flags.gil)
print(flags.safe_path, flags.isolated, flags.ignore_environment, flags.no_site)
print(flags.dev_mode, flags.utf8_mode, flags.hash_randomization)
old_limit = sys.get_int_max_str_digits()
try:
    sys.dont_write_bytecode = True
    sys.pycache_prefix = 'bytecode'
    sys.set_int_max_str_digits(700)
    print(sys.dont_write_bytecode, sys.pycache_prefix, sys.get_int_max_str_digits())
    print(flags is sys.flags, flags.dont_write_bytecode, flags.int_max_str_digits)
finally:
    sys.set_int_max_str_digits(old_limit)
    sys.dont_write_bytecode = False
    sys.pycache_prefix = None
for name in ('debug', 'gil', 'extra', 'n_fields'):
    try:
        setattr(flags, name, 42)
    except AttributeError as exc:
        print(name, str(exc))
try:
    del flags.safe_path
except AttributeError as exc:
    print(str(exc))
try:
    type(flags)(tuple(flags))
except TypeError as exc:
    print(str(exc))
