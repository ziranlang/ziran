# Covers: Dict
events = []
class Key:
    def __init__(self, name): self.name = name
    def __hash__(self):
        events.append('h:' + self.name)
        return 42
    def __eq__(self, other):
        events.append('e:' + self.name + ':' + other.name)
        return self.name == other.name

def value(label):
    events.append('v:' + label)
    return label

first = Key('first')
d = {first: value('one'), Key('first'): value('two'), Key('other'): value('three')}
print(list(d.values()), next(iter(d)) is first, events)
events.clear()
copy = dict(d)
print('constructor', events, list(copy.values()))
events.clear()
copy = {**d}
print('unpack', events, list(copy.values()))
events.clear()
copy = d.copy()
print('copy', events, list(copy.values()))
events.clear()
copy = d | {Key('first'): 19}
print('union', list(copy.values()), next(iter(copy)) is first, events)
events.clear()
alias = d
d |= [(Key('first'), 31), ('extra', 7)]
print('inplace', d is alias, list(d.values()), events)
events.clear()
try:
    bad = {**[('x', 1)]}
except TypeError:
    print('unpack-requires-mapping')
for call in [lambda: d | [('x', 1)], lambda: [('x', 1)] | d]:
    try: call()
    except TypeError: print('union-requires-dict')
get = d.get
pop = d.pop
copy = d.copy
clear = d.clear
print('bound', get(Key('first')), pop('extra'), len(copy()))
print(events)
clear()
print('cleared', len(d))

# Dense and sparse copies retain insertion hashes and collision layout.
for count in [4, 10, 20]:
    d = {}
    for n in range(count): d[Key(str(n))] = n
    events.clear()
    clone = d.copy()
    print('dense-copy', count, events)
    events.clear()
    print(clone[Key(str(count - 1))], events)
    for n in range(count // 2): del d[Key(str(n))]
    events.clear()
    clone = d.copy()
    print('sparse-copy', count, events)
    events.clear()
    print(clone[Key(str(count - 1))], events)

# Mapping patterns perform a single lookup and retain ordered rest entries.
events.clear()
d = {first: 9, 'x': 7, 'y': None}
events.clear()
match d:
    case {'x': found, **rest}:
        print('pattern', found, list(rest.values()), next(iter(rest)) is first, events)
    case _:
        print('pattern-miss')

# Saved and dynamic descriptor routes use the same dictionary policy.
d = {'x': None}
print('dynamic', getattr(d, 'get')('x', 9), dict.get(d, 'x', 9))
item = d.__getitem__
print('dunder', item('x'), dict.__contains__(d, 'x'))
try:
    dict.get([], 'x')
except TypeError:
    print('descriptor-receiver')

# A dense copy with spare capacity retains its probe layout.
d = {}
for n in range(6): d[Key(str(n))] = n
del d[Key('0')]
events.clear()
clone = d.copy()
print('dense-spare', events)
events.clear()
print(clone[Key('5')], events)

events.clear()
d = {Key('0'): value('0'), Key('1'): value('1'), Key('2'): value('2'), Key('3'): value('3'), Key('4'): value('4'), Key('5'): value('5'), Key('6'): value('6'), Key('7'): value('7'), Key('8'): value('8'), Key('9'): value('9'), Key('10'): value('10'), Key('11'): value('11'), Key('12'): value('12'), Key('13'): value('13'), Key('14'): value('14'), Key('15'): value('15')}
print("literal-16", len(d), events)

events.clear()
d = {Key('0'): value('0'), Key('1'): value('1'), Key('2'): value('2'), Key('3'): value('3'), Key('4'): value('4'), Key('5'): value('5'), Key('6'): value('6'), Key('7'): value('7'), Key('8'): value('8'), Key('9'): value('9'), Key('10'): value('10'), Key('11'): value('11'), Key('12'): value('12'), Key('13'): value('13'), Key('14'): value('14'), Key('15'): value('15'), Key('16'): value('16')}
print("literal-17", len(d), events)

events.clear()
d = {Key('0'): value('0'), Key('1'): value('1'), Key('2'): value('2'), Key('3'): value('3'), Key('4'): value('4'), Key('5'): value('5'), Key('6'): value('6'), Key('7'): value('7'), Key('8'): value('8'), Key('9'): value('9'), Key('10'): value('10'), Key('11'): value('11'), Key('12'): value('12'), Key('13'): value('13'), Key('14'): value('14'), Key('15'): value('15'), Key('16'): value('16'), Key('17'): value('17'), Key('18'): value('18')}
print("literal-19", len(d), events)

events.clear()
d = {Key('0'): value('0'), Key('1'): value('1'), Key('2'): value('2'), Key('3'): value('3'), Key('4'): value('4'), Key('5'): value('5'), Key('6'): value('6'), Key('7'): value('7'), Key('8'): value('8'), Key('9'): value('9'), Key('10'): value('10'), Key('11'): value('11'), Key('12'): value('12'), Key('13'): value('13'), Key('14'): value('14'), Key('15'): value('15'), Key('16'): value('16'), Key('17'): value('17'), Key('18'): value('18'), Key('19'): value('19'), Key('20'): value('20'), Key('21'): value('21'), Key('22'): value('22'), Key('23'): value('23'), Key('24'): value('24'), Key('25'): value('25'), Key('26'): value('26'), Key('27'): value('27'), Key('28'): value('28'), Key('29'): value('29'), Key('30'): value('30'), Key('31'): value('31'), Key('32'): value('32'), Key('33'): value('33')}
print("literal-34", len(d), events)

events.clear()
d = {**{Key("merge"): 1}, Key("first"): value("first"), Key("other"): value("other")}
print("unpack-group", list(d.values()), events)

# Dictionary view and reverse iterator types retain their distinct identities.
d = {'a': 1, 'b': 2}
for values in [d, d.keys(), d.values(), d.items()]:
    for first, second in [(iter(values), iter(values)),
                          (reversed(values), reversed(values))]:
        print('iterator-type', type(first).__name__,
              type(first) is type(second), isinstance(first, type(second)),
              iter(first) is first, list(first) == list(second))
