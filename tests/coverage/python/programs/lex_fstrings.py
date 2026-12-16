# Covers: stdlib.tokenize
from io import StringIO
from tokenize import generate_tokens, untokenize, tok_name

for source in ['f"{x}"', 'x = f"prefix {item!r:>8} tail"\n', 'fr"x={{y}} {v:{w}.{d}f}!"', 'f"{x=}, {obj[1:3]}"', 'f"{f\'{v}\'}"', 'f"""a\n{n + 2}\nz"""', 'f"{{}}" f"{value:}"', 'f"{x if y else {1: 2}}"']:
    parts = list(generate_tokens(StringIO(source).readline))
    for t in parts:
        print(tok_name[t.exact_type], repr(t.string), t.start, t.end, repr(t.line))
    print(repr(untokenize(parts)), repr(untokenize([(t.type, t.string) for t in parts])))
