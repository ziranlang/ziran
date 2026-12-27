# Covers: stdlib.re.error.args stdlib.re.error.add_note stdlib.re.error.with_traceback
import re

error = re.error('bad repeat', 'a\nb', 2)
print(re.error.args.__get__(error))
print(re.error.add_note(error, 'check quantifier'), error.__notes__)
print(re.error.with_traceback(error, None) is error)
