# Covers: stdlib.tabnanny stdlib.tokenize stdlib.tabnanny.NannyNag
# Calls: stdlib.tabnanny.NannyNag.get_line stdlib.tabnanny.NannyNag.get_lineno stdlib.tabnanny.NannyNag.get_msg stdlib.tabnanny.process_tokens
from tabnanny import Whitespace, process_tokens, NannyNag, format_witnesses
from io import StringIO
from tokenize import generate_tokens

for a, b in [('   ', '\t'), ('  \t', ' \t'), ('  \t\t ', '\t  \t '), ('\t', '\t '), ('    ', '  ')]:
    x, y = Whitespace(a), Whitespace(b)
    print(x.n, x.nt, x.norm, x.is_simple, x.longest_run_of_spaces(), [x.indent_level(k) for k in [1, 3, 4, 8]])
    print(x.equal(y), x.less(y), x.not_equal_witness(y), x.not_less_witness(y))
    print(format_witnesses(x.not_equal_witness(y)))
for code in ['if x:\n    v = 3\n', 'if x:\n  if y:\n\tpass\n', 'if x:\n\tpass\n        foo()\n']:
    try:
        print(process_tokens(generate_tokens(StringIO(code).readline)))
    except NannyNag as e:
        print(e.get_lineno(), e.get_msg(), repr(e.get_line()))
