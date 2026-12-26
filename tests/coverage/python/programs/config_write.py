# Covers: stdlib.configparser
# Calls: stdlib.configparser.ConfigParser stdlib.configparser.ConfigParser.add_section stdlib.configparser.ConfigParser.items stdlib.configparser.ConfigParser.read_dict stdlib.configparser.ConfigParser.remove_option stdlib.configparser.ConfigParser.remove_section stdlib.configparser.ConfigParser.set stdlib.configparser.ConfigParser.write stdlib.configparser.RawConfigParser stdlib.configparser.RawConfigParser.items stdlib.configparser.RawConfigParser.read_file stdlib.configparser.RawConfigParser.sections stdlib.configparser.SectionProxy.items stdlib.configparser.SectionProxy.keys stdlib.io.StringIO stdlib.io.StringIO.getvalue stdlib.io.StringIO.seek
from configparser import ConfigParser, RawConfigParser
from io import StringIO

c = ConfigParser()
c.read_dict({'DEFAULT': {'Count': 3}, 'A': {'answer': 42, 'Enabled': True}, 'B': {}})
a = c['A']
print(a.name, a.parser is c, dict(a), list(a.items()))
c.set('A', 'Answer', '7')
a['msg'] = 'hello\nsecond line'
c['B'] = {'name': 'Bob', 'Count': '4'}
print(c.items('A'), c.items('B'), c.remove_option('B', 'count'), c['B']['count'])
print(a.getint('answer'), a.getboolean('Enabled'), list(a.keys()))
del a['answer']
c.add_section('C')
print(c.remove_section('C'), c.remove_section('C'), c.remove_option('A', 'missing'))
stream = StringIO()
c.write(stream, space_around_delimiters=False)
print(repr(stream.getvalue()))
stream.seek(0)
d = RawConfigParser()
d.read_file(stream)
print(d.sections(), d.items('A'))
del d['B']
print(list(d), 'A' in d, 'B' in d, 'count' in d['A'])
