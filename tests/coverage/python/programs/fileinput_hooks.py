# Covers: stdlib.fileinput
from fileinput import FileInput
from io import StringIO

def custom(name, mode, *, encoding, errors):
    print(name, mode, encoding, errors)
    return StringIO(name + '\n' + name)

with FileInput(['x', 'y'], openhook=custom, encoding='utf-8', errors='strict') as stream:
    print(list(stream))
for call in [lambda: FileInput('a', mode='w'), lambda: FileInput('a', openhook=True),
             lambda: FileInput('a', inplace=True, openhook=custom), lambda: FileInput('a', mode='rb', encoding='ascii')]:
    try:
        call().close()
    except ValueError as e:
        print(str(e))
