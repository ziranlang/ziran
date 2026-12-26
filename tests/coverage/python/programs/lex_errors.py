# Covers: stdlib.tokenize stdlib.tokenize.TokenError stdlib.tokenize.generate_tokens
from tokenize import generate_tokens, TokenError
from io import StringIO

for text in ['x = (3\n', '"""hello\nworld', 'x = "bad\n', 'x = [\n  #hi\n', 'if ok:\n    pass\n  pass\n', 'x = \\']:
    try:
        print([(t.type, t.string) for t in generate_tokens(StringIO(text).readline)])
    except TokenError as e:
        print(type(e).__name__, e.args)
    except IndentationError as e:
        print(e.msg, e.lineno)

for text in ['0x', 'a = 0b12', 'z = 0o_9', '1_2_', '1.25e+', 'f"{x"', 'f"x}"', 'x=1\x00', 'x = \\y', 'x = \\\n']:
    try:
        print(list(generate_tokens(StringIO(text).readline)))
    except TokenError as e:
        print(e.args)
