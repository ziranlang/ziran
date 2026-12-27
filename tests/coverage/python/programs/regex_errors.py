# Covers: stdlib.re.PatternError stdlib.re.error
# Calls: stdlib.re.PatternError.add_note stdlib.re.PatternError.with_traceback
import re

print(re.error is re.PatternError)
for exc in (re.PatternError('broken', 'a\nbc', 3), re.error('missing', '(abc', 0)):
    print(exc.args, exc.lineno, exc.colno)
    exc.add_note('first')
    exc.add_note('second')
    print(exc.__notes__, exc.with_traceback(None) is exc)
