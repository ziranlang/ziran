# Covers: stdlib.os.error stdlib.os.error.add_note stdlib.os.error.args stdlib.os.error.characters_written stdlib.os.error.errno stdlib.os.error.filename stdlib.os.error.filename2 stdlib.os.error.strerror stdlib.os.error.with_traceback
import os
from os import error

print(os.error is OSError, error is os.error)
exc = os.error(2, 'missing', 'input.txt', None, 'output.txt')
print(type(exc).__name__, os.error.args.__get__(exc), os.error.errno.__get__(exc))
print(os.error.filename.__get__(exc), os.error.filename2.__get__(exc), os.error.strerror.__get__(exc))
print(os.error.add_note(exc, 'reading'), exc.__notes__)
print(os.error.with_traceback(exc, None) is exc)
print(os.error.characters_written.__get__(error(11, 'busy', 42)))
