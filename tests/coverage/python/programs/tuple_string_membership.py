# Covers: builtin.tuple
for value in ('', 'α', 'a\x00b', '🙂', 'missing', None, 1, b'a', ['α']):
    print(value in ('α', '', 'a\x00b', '🙂'), value not in ('α', '', 'a\x00b', '🙂'))


class Probe:
    def __eq__(self, other):
        print('compare', other)
        if other == 'raise':
            raise ValueError('stop')
        return [other] if other == 'hit' else []


def needle():
    print('needle')
    return Probe()


def item(value):
    print('item', value)
    return value


print(needle() in ('miss', 'miss', 'hit', 'raise'))
print(needle() not in ('miss', 'hit', 'raise'))
print(needle() in ())
print(needle() in (item('hit'), item('later')))
try:
    print(needle() in ('miss', 'raise', 'hit'))
except ValueError as error:
    print(error)
print('α' in ('α', 'β') == ('α', 'β'))
print('β' not in ('α', 'β') == item('skipped'))
print(tuple(['left', 'right']) == ('left', 'right'))


class Folded(str):
    def __eq__(self, other):
        print('folded', other)
        return self.lower() == other.lower()


print(Folded('YES') in ('no', 'yes', 'later'))
print(Folded('YES') not in ('no', 'maybe'))
