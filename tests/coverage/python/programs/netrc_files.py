# Covers: stdlib.netrc
import netrc


def read(text):
    with open('entries.conf', 'w', encoding='utf-8') as file:
        file.write(text)
    return netrc.netrc('entries.conf')


entries = read('# comment\nmachine first login "Māra Wu" account reports\n'
               'machine second user one\\ two # note\naccount "a\\\"b"\n'
               'macdef start\ncd archive\nget list\n\n'
               'default login anonymous\n')
print(entries.hosts, entries.macros)
for host in ('first', 'second', 'other'):
    print(entries.authenticators(host))
print(repr(entries))
print(read('machine first login a\nmachine first user b').authenticators('first'))
print(read('').authenticators('absent'))
field = ' '.join(str(n) for n in range(4))
parsed = read('machine tokens password "' + field + '"')
print(parsed.authenticators('tokens')[2] == field)
for text in ('machine', 'unknown item', 'machine example\nwrong key', 'macdef test\nline\n'):
    try:
        read(text)
    except netrc.NetrcParseError as error:
        print(str(error), error.filename, error.lineno, error.msg)
