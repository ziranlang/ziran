# Covers: stdlib.tokenize
from tokenize import generate_tokens, tok_name, untokenize
from io import StringIO

for line in ['1. .25 1_000 2e+8 0x_FF 0o7 0b1011 1.5j .2e-3J\n', 'a **= 2; b //= 4; c >>= 1; d @= y; x := ...\n', 'a = 1 + \\\n  2\n', "s = r'a\\n' + b\"abc\" + u'hello'\n", "doc = '''first\nsecond'''\nx=3\n"]:
    tokens = list(generate_tokens(StringIO(line).readline))
    print([(tok_name[t.type], t.string, t.start, t.end) for t in tokens])
    print(repr(untokenize(tokens)))
