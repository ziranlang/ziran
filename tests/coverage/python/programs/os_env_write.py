# Covers: stdlib.os.putenv stdlib.os.unsetenv
import os
import posix


class Name:
    def __init__(self, name):
        self.name = name

    def __fspath__(self):
        print('path', repr(self.name))
        return self.name


# The POSIX API changes the process environment. Python's mapping keeps
# its original values, including the distinction between unset and empty.
key = 'ZX_ENV_TEST_0A9C'
print(os.putenv(key, 'first'), os.getenv(key))
print(posix.putenv(Name(os.fsencode(key)), Name('γ=δ')), os.getenvb(os.fsencode(key)))
print(os.putenv(b'ZX_ENV_TEST_0A9C', b'\xff'), os.getenv(key, 'absent'))
print(os.unsetenv(Name(key)), posix.unsetenv(key), os.getenv(key))
path = os.getenv('PATH')
parts = os.get_exec_path()
try:
    print(os.putenv('PATH', ''), os.getenv('PATH') == path, os.get_exec_path() == parts)
    print(os.unsetenv(b'PATH'), os.getenv('PATH') == path, os.get_exec_path() == parts)
finally:
    if path is not None:
        os.putenv('PATH', path)

for bad in ('', 'bad=key', b'bad=key', 'a\x00b', b'x\x00', 47, None, bytearray(b'ab'), Name(4)):
    try:
        print(os.putenv(bad, 'v'))
    except (TypeError, ValueError, OSError) as error:
        print(type(error).__name__, str(error))
    try:
        print(os.unsetenv(bad))
    except (TypeError, ValueError, OSError) as error:
        print(type(error).__name__, str(error))
for name, value in ((key, 12), (key, b'\x00'), ('bad=key', None), ('bad=key', 'x\x00'),
                    (Name('bad\x00'), Name('unused'))):
    try:
        print(os.putenv(name, value))
    except (TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
