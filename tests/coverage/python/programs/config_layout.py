# Covers: stdlib.configparser stdlib.configparser.UNNAMED_SECTION
import configparser as cp
from io import StringIO

p = cp.ConfigParser(allow_no_value=True, delimiters=('=>',), inline_comment_prefixes=('#', ';'), strict=False, default_section='global')
p.read_string('''[global]
shared => ok
[one]
# ignored
flag
foo => old
Foo => value#1 ; ignore
    next

    last # ignore
[one]
bar => more
''')
print(p.sections(), p.items('one'), p['one']['flag'] is None)
f = StringIO()
p.write(f)
print(repr(f.getvalue()))
u = cp.ConfigParser(allow_unnamed_section=True)
u.read_string('top=1\n[a]\nanswer=2\n')
print(u.sections(), u[cp.UNNAMED_SECTION]['top'], u.items('a'))
v = cp.ConfigParser(converters={'words': lambda value: value.split(',')})
v.optionxform = str
v.read_string('[Items]\nCase=a,b,c\ncase=other\n')
print(v.getwords('Items', 'Case'), v['Items'].getwords('case'), list(v['Items']))
