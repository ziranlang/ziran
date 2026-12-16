# Covers: stdlib.tokenize stdlib.token stdlib.io
from io import StringIO
import tokenize, token

for source in ['x += 1 # hi\n', 'if n:\n    value = (2 +\n             3)\n    # test\n    return value\nprint(4)', 'αβ = "🍏"\n\n# comment', 'def f(a: int=0, /, **kw) -> int:\n\treturn a ** 2\n', '', '  # comment\n   \n']:
    tokens = list(tokenize.generate_tokens(StringIO(source).readline))
    for t in tokens:
        print(t, token.tok_name[t.exact_type], tuple(t)[:2])
    print(repr(tokenize.untokenize(tokens)))
