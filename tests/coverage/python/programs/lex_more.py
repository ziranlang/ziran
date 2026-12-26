# Covers: stdlib.tokenize stdlib.token
# Calls: stdlib.tokenize.TokenInfo
from tokenize import generate_tokens, untokenize, TokenInfo
from token import NAME, OP, STRING, NEWLINE, ENDMARKER
from io import StringIO

for text in ['x=123', 's="a" "b"\n', 'if x:\n    a = 1\n    if y:\n        z = (3, 4)\n    pass\n', 'z=1\r\n', 'a=1   \n', 'x = 1  # comment\n', '   ']:
    ts = list(generate_tokens(StringIO(text).readline))
    print([(t.type, t.string, t.start, t.end) for t in ts])
    print(repr(untokenize(ts)), repr(untokenize([(t.type, t.string) for t in ts])))
print(TokenInfo(OP, '<<=', (1, 3), (1, 6), 'x <<= 2').exact_type)
