# Covers: stdlib._tokenize stdlib.token
from io import StringIO
import _tokenize
from token import tok_name

for source in ['x += 1 # hi\n', 'if a:\n  y = [\n  2, 4]\n  z = 6\ny', '# hi\n\npass\n', 'αβ = "abc"']:
    for extra in (False, True):
        for kind, value, start, end, line in _tokenize.TokenizerIter(StringIO(source).readline, extra_tokens=extra):
            print(tok_name[kind], repr(value), start, end, repr(line))
