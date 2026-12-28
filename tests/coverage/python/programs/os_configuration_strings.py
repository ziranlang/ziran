# Covers: stdlib.os.confstr stdlib.os.ctermid
import os
import posix

print(os.ctermid(), posix.ctermid(), os.confstr('CS_PATH') == os.defpath)
for name, key in sorted(os.confstr_names.items()):
    print(name, key, repr(os.confstr(name)), repr(posix.confstr(key)))

# The Linux ABI also accepts numbers with no public Python name.
for key in (1, 4, 5, *range(1116, 1150)):
    print(key, repr(os.confstr(key)))

for value in (True, False, 0, 1108, -1, 9999, 3.75, None, 'CS_PATH', 2**40):
    posix.confstr_names['custom'] = value
    try:
        print(os.confstr('custom'))
    except (OSError, TypeError, OverflowError) as error:
        print(type(error).__name__, str(error))
for bad in ('missing', 'CS_PATH\x00', b'CS_PATH', None, -1, 6, 999, 1008, 1150, 1.25, 2**70):
    try:
        print(os.confstr(bad))
    except (OSError, TypeError, ValueError, OverflowError) as error:
        print(type(error).__name__, str(error))
