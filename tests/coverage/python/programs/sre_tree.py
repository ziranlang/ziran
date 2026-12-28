# Covers: stdlib.sre_parse
import re
import warnings

with warnings.catch_warnings():
    warnings.simplefilter('ignore', DeprecationWarning)
    import sre_parse as parser

for pattern in (r'ab(c|d){2,4}', r'(?P<a>x+)(?P=a)', r'(?<=xy)(?:ab|cd)z?',
                r'(a)?(?(1)yes|no)', r'(?i:ab)[^0-9]\s', r'(?>ab|c)++',
                r'(?x) a b  # end', r'\x41\u0345\U0001F680', b'\xff[ab]+'):
    tree = parser.parse(pattern)
    print(pattern, tree, tree.getwidth(), tree.state.flags, tree.state.groups,
          tree.state.groupdict, tree.state.groupwidths)
    print(tree[:1].getwidth())
compiled = re.compile(r'(?P<key>\w+)=(\d+)')
print(parser.parse_template(r'\g<key>:\2\n\g<0>', compiled))
for bad in ('[z-a]', r'\g', 'a{5,2}', 'x\n(ab', '*x', r'(a)\2', b'\xff['):
    try:
        parser.parse(bad)
    except re.PatternError as exc:
        print(exc.msg, exc.pattern, exc.pos, exc.lineno, exc.colno)
