# Covers: stdlib.string.Template stdlib.string.Template.braceidpattern stdlib.string.Template.delimiter stdlib.string.Template.flags stdlib.string.Template.get_identifiers stdlib.string.Template.idpattern stdlib.string.Template.is_valid stdlib.string.Template.pattern stdlib.string.Template.safe_substitute stdlib.string.Template.substitute
import re
import string

s = string.Template('Hello $name, ${item}_size $$ ${item} $name')
print(string.Template.delimiter, string.Template.idpattern, string.Template.braceidpattern)
print(string.Template.flags, string.Template.pattern.findall('$a ${b} $$ $!'))
print(string.Template.is_valid(s), string.Template.get_identifiers(s))
print(string.Template.substitute(s, {'name': 'Jo', 'item': 'file'}, name='Ann'))
print(string.Template.safe_substitute(s, name='x'))
for value in ('$x$9', 'line\ninvalid ${', 'no placeholder', '${name} $name', '$$'):
    t = string.Template(value)
    print(t.is_valid(), t.get_identifiers(), t.safe_substitute(name='Ada'))
    try:
        print(t.substitute(name='Ada', x='X'))
    except ValueError as exc:
        print(str(exc))
try:
    s.substitute({})
except KeyError as exc:
    print(exc.args)

class Custom(string.Template):
    delimiter = '@'
    braceidpattern = '[0-9]+'

custom = Custom('@@ @name @{42} @name')
print(custom.get_identifiers(), custom.is_valid(), custom.substitute({'42': 'answer'}, name='Ada'))
print(string.Template('$İ $K $aé $é $_A').safe_substitute(_A=0, a=1))

class CaseSensitive(string.Template):
    flags = 0

print(CaseSensitive('$UP $low $CAPS').safe_substitute(UP='top', low='bottom'))

print(re.I, str(re.M), repr(re.I | re.M), re.NOFLAG, re.I == 2)
print(re.I is string.Template.flags, string.Template.pattern.flags)
print(re.findall('xy', 'Xy', re.I), re.compile('aa', flags=re.I).flags)
